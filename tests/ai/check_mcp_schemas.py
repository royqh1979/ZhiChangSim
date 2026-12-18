#!/usr/bin/env python3

import json
import os
import pathlib
import subprocess
import sys
import tempfile

from jsonschema import Draft202012Validator


class Client:
    def __init__(self, executable, workspace):
        self.process = subprocess.Popen(
            [executable, "--workspace-root", workspace],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8")
        self.request_id = 0
        self.tools = {}
        self.calls = 0

    def request(self, method, params):
        self.request_id += 1
        frame = {"jsonrpc": "2.0", "id": self.request_id, "method": method, "params": params}
        self.process.stdin.write(json.dumps(frame, separators=(",", ":")) + "\n")
        self.process.stdin.flush()
        line = self.process.stdout.readline()
        if not line:
            raise RuntimeError(f"MCP server stopped: {self.process.stderr.read()}")
        response = json.loads(line)
        if "error" in response:
            raise RuntimeError(response["error"])
        return response["result"]

    def discover(self):
        self.request("initialize", {"protocolVersion": "2025-11-25", "capabilities": {}, "clientInfo": {}})
        tools = self.request("tools/list", {})["tools"]
        self.tools = {tool["name"]: tool for tool in tools}
        for tool in tools:
            Draft202012Validator.check_schema(tool["inputSchema"])
            Draft202012Validator.check_schema(tool["outputSchema"])

    def call(self, name, arguments):
        tool = self.tools[name]
        Draft202012Validator(tool["inputSchema"]).validate(arguments)
        result = self.request("tools/call", {"name": name, "arguments": arguments})
        if result.get("isError"):
            raise RuntimeError(f"{name}: {result['structuredContent']}")
        Draft202012Validator(tool["outputSchema"]).validate(result["structuredContent"])
        self.calls += 1
        return result["structuredContent"]

    def close(self):
        self.process.stdin.close()
        if self.process.wait(timeout=15) != 0:
            raise RuntimeError(self.process.stderr.read())


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: check_mcp_schemas.py <ZHICHANGSIM_AI_EXECUTABLE>")
    temporary_root = os.environ.get("TMP") or os.environ.get("TEMP")
    if not temporary_root:
        raise SystemExit("TMP or TEMP is required")
    with tempfile.TemporaryDirectory(prefix="qds-ai-schemas.", dir=temporary_root) as workspace:
        client = Client(sys.argv[1], workspace)
        try:
            client.discover()
            if len(client.tools) != 28:
                raise RuntimeError(f"Expected 28 tools, got {len(client.tools)}")
            client.call("zhichangsim.list_help_topics", {"query": "random uniform"})
            client.call("zhichangsim.get_help", {"topicId": "elements.stock-flow"})
            created = client.call("zhichangsim.create_document", {})
            document_id = created["documentId"]
            element = {"kind": "variable", "displayName": "Demand", "equation": "100",
                       "modelParameter": True,
                       "parameterRange": {"minimum": 0, "maximum": 1000, "step": 1}}
            projection = {"viewId": "1", "layerId": "1", "x": 80, "y": 60}
            edited = client.call("zhichangsim.edit_document", {
                "documentId": document_id,
                "change": {"type": "put_element", "element": element, "projections": [projection]}})
            element_id = edited["result"]["elementId"]
            client.call("zhichangsim.describe_document", {"documentId": document_id})
            client.call("zhichangsim.list_elements", {"documentId": document_id, "pageSize": 100})
            client.call("zhichangsim.get_element", {"documentId": document_id, "elementId": element_id})
            client.call("zhichangsim.validate_document", {"documentId": document_id, "mode": "compile"})
            run = client.call("zhichangsim.run_simulation", {
                "documentId": document_id, "label": "Schema", "targets": ["demand"]})
            run_id = run["runId"]
            client.call("zhichangsim.list_runs", {"documentId": document_id})
            client.call("zhichangsim.describe_run", {"documentId": document_id, "runId": run_id})
            client.call("zhichangsim.get_run_series", {
                "documentId": document_id, "runId": run_id, "target": "demand", "pageSize": 5})
            client.call("zhichangsim.analyze_causes", {
                "documentId": document_id, "target": "demand", "direction": "causes"})
            client.call("zhichangsim.analyze_causal_chain", {
                "documentId": document_id, "source": "demand", "target": "demand"})
            client.call("zhichangsim.analyze_loops", {"documentId": document_id})
            client.call("zhichangsim.check_units", {"documentId": document_id})
            monte_carlo = client.call("zhichangsim.run_monte_carlo", {
                "documentId": document_id, "sampleCount": 5, "designSeed": 42, "runSeed": 7,
                "targets": ["demand"]})
            experiment_id = monte_carlo["experimentId"]
            client.call("zhichangsim.describe_monte_carlo", {
                "documentId": document_id, "experimentId": experiment_id, "target": "demand"})
            client.call("zhichangsim.get_monte_carlo_cases", {
                "documentId": document_id, "experimentId": experiment_id, "pageSize": 5})
            sensitivity = client.call("zhichangsim.run_sensitivity", {
                "documentId": document_id, "targets": ["demand"]})
            sensitivity_id = sensitivity["sensitivityId"]
            client.call("zhichangsim.describe_sensitivity", {
                "documentId": document_id, "sensitivityId": sensitivity_id})
            client.call("zhichangsim.render_model_image", {
                "documentId": document_id, "path": "model.png", "format": "png", "scale": 1})
            client.call("zhichangsim.delete_run", {"documentId": document_id, "runId": run_id})
            client.call("zhichangsim.delete_monte_carlo", {
                "documentId": document_id, "experimentId": experiment_id})
            client.call("zhichangsim.delete_sensitivity", {
                "documentId": document_id, "sensitivityId": sensitivity_id})
            client.call("zhichangsim.save_document", {"documentId": document_id, "path": "model.qds"})
            client.call("zhichangsim.close_document", {"documentId": document_id})
            opened = client.call("zhichangsim.open_document", {"path": "model.qds"})
            client.call("zhichangsim.close_document", {"documentId": opened["documentId"]})
        finally:
            client.close()
        print(f"tools={len(client.tools)} successful_validated_calls={client.calls}")


if __name__ == "__main__":
    main()
