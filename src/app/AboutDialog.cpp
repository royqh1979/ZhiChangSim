#include "AboutDialog.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFontInfo>
#include <QGroupBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("aboutDialog"));
    setWindowTitle(tr("About ZhiChangSim"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);

    auto *title = new QLabel(tr("ZhiChangSim"), this);
    title->setObjectName(QStringLiteral("aboutTitleLabel"));
    QFont titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPixelSize(QFontInfo(titleFont).pixelSize() + 6);
    title->setFont(titleFont);

    auto *version = new QLabel(tr("Version: %1").arg(QCoreApplication::applicationVersion()), this);
    version->setObjectName(QStringLiteral("aboutVersionLabel"));
    auto *description = new QLabel(tr("A system dynamics modeling and simulation application."), this);
    description->setObjectName(QStringLiteral("aboutDescriptionLabel"));
    description->setWordWrap(true);
    auto *qt = new QLabel(tr("Built with Qt %1").arg(QString::fromLatin1(qVersion())), this);
    qt->setObjectName(QStringLiteral("aboutQtLabel"));

    const QString projectUrl = QStringLiteral("https://github.com/royqh1979/ZhiChangSim");
    auto *project = new QLabel(tr("Project: <a href=\"%1\">%1</a>").arg(projectUrl), this);
    project->setObjectName(QStringLiteral("aboutProjectLabel"));
    project->setOpenExternalLinks(true);
    project->setTextInteractionFlags(Qt::TextBrowserInteraction);
    project->setWordWrap(true);

    auto *licenseGroup = new QGroupBox(tr("License"), this);
    licenseGroup->setObjectName(QStringLiteral("aboutLicenseGroup"));
    auto *license = new QPlainTextEdit(licenseGroup);
    license->setObjectName(QStringLiteral("aboutLicenseText"));
    license->setReadOnly(true);
    license->setPlainText(QStringLiteral(
        "This program is free software: you can redistribute it and/or modify it under the terms of the "
        "GNU General Public License as published by the Free Software Foundation, either version 3 of the "
        "License, or (at your option) any later version.\n\n"
        "This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without "
        "even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU "
        "General Public License for more details.\n\n"
        "You should have received a copy of the GNU General Public License along with this program. "
        "If not, see <https://www.gnu.org/licenses/>."));
    auto *licenseLayout = new QVBoxLayout(licenseGroup);
    licenseLayout->addWidget(license);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->setObjectName(QStringLiteral("aboutButtons"));
    buttons->button(QDialogButtonBox::Close)->setObjectName(QStringLiteral("aboutCloseButton"));

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(title);
    layout->addWidget(version);
    layout->addWidget(description);
    layout->addWidget(qt);
    layout->addWidget(project);
    layout->addWidget(licenseGroup, 1);
    layout->addWidget(buttons);
    resize(520, 360);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}
