# ZhiChangSim documentation

ZhiChangSim helps you make your understanding of a system visible, test its implications, and examine whether the explanation holds together. It supports two related kinds of work with different purposes:

- **Causal loop diagrams (CLDs)** support qualitative analysis and systems thinking. Use them to discuss causal assumptions, recognize reinforcing and balancing feedback, and explain where growth, constraint, and delay come from.
- **System-dynamics Stock–Flow models** support quantitative analysis. Define accumulation, rates of change, and equations, then simulate behavior over time and compare inputs or scenarios.

To let a compatible MCP client assist with modeling, select the **AI Application** component during installation. The separate `zhichangsim-ai` application can create, inspect, save, and analyze QDS documents in an authorized workspace. It has no traditional window and never saves implicitly; ordinary interactive modeling does not require it.

If you are still discussing which factors influence one another, start with the [subscription-service CLD](modeling.md#qualitative-path). If you need to know when inventory recovers or how much an adjustment oscillates, start with the [Workforce–Inventory quantitative walkthrough](modeling.md#quantitative-path). Both paths use installed examples, so you can complete them before building anything from scratch.

## How to use this documentation

- [Overview and modeling paths](user-guide.md): compare the two approaches and see how simulation, interaction, structural analysis, and distribution analysis fit together.
- [Build your first models](modeling.md): work through real business questions, then learn to create, check, and save your own models.
- **Core tasks**: read about [structure and behavior](causal-analysis.md), [Runs](runs.md), [parameters and interaction](parameters.md), and [uncertainty experiments](experiments.md) as you need them.
- **Specialized topics**: explore [Lookup, Data, and arrays](data-arrays.md), followed by [advanced modeling](advanced.md) when your model requires them.
- [Modeling Language Reference](modeling-reference.md): look up exact semantics for equations, functions, arrays, units, random streams, and evaluation phases.

If the **Examples** component is installed, choose **File → Open** in the application and browse to the `examples` directory. The `.qds` links in this guide point to those same models. Keep companion files beside examples that use external data.

The complete site, screenshots, and static assets are installed locally. No internet connection is required. Switching documentation languages in the browser does not change the application language.
