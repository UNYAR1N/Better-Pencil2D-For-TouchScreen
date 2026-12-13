
/*

Pencil2D - Traditional Animation Software
Copyright (C) 2005-2007 Patrick Corrieri & Pascal Naidon
Copyright (C) 2012-2020 Matthew Chiawen Chang

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; version 2 of the License.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

*/
#include "pencil2d.h"

#include <memory>

#include <QDebug>
#include <QFileOpenEvent>
#include <QIcon>
#include <QLibraryInfo>
#include <QSettings>
#include <QTranslator>
#include <QLockFile>
#include <QStandardPaths>
#include <QDir>
#include <QMessageBox>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>

#include "commandlineexporter.h"
#include "commandlineparser.h"
#include "mainwindow2.h"
#include "pencildef.h"
#include "platformhandler.h"


#if QT_VERSION < QT_VERSION_CHECK(5, 14, 0)
#include <clocale>
#endif

Pencil2D::Pencil2D(int& argc, char** argv) :
    QApplication(argc, argv)
{
    // Set organization and application name
    setOrganizationName("Pencil2D");
    setOrganizationDomain("pencil2d.org");
    setApplicationName("Pencil2D");
    setApplicationDisplayName("Pencil2D");

    // Set application version
    setApplicationVersion(APP_VERSION);

    // Set application icon
    setWindowIcon(QIcon(":/icons/icon.png"));

#if QT_VERSION >= QT_VERSION_CHECK(5, 7, 0)
    // Associate the application with our desktop entry
    setDesktopFileName("org.pencil2d.Pencil2D");
#endif
    installTranslators();

    applyTheme(isDarkThemeSetting());
}

bool Pencil2D::isDarkThemeSetting()
{
    QSettings settings(PENCIL2D, PENCIL2D);
    return settings.value("DarkTheme", true).toBool(); // dark is the default
}

void Pencil2D::setDarkThemeSetting(bool dark)
{
    QSettings settings(PENCIL2D, PENCIL2D);
    settings.setValue("DarkTheme", dark);
}

void Pencil2D::applyTheme(bool dark)
{
    QApplication::setStyle(QStyleFactory::create("Fusion"));

    if (!dark)
    {
        QApplication::setPalette(QApplication::style()->standardPalette());
        qApp->setStyleSheet(QString());
        return;
    }

    const QColor window(0x2a, 0x2b, 0x30);
    const QColor panel(0x23, 0x24, 0x28);
    const QColor base(0x1b, 0x1c, 0x20);
    const QColor button(0x3a, 0x3c, 0x44);
    const QColor text(0xe8, 0xe9, 0xec);
    const QColor muted(0x8b, 0x8e, 0x98);
    const QColor accent(0x4c, 0x9a, 0xff);

    QPalette p;
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, panel);
    p.setColor(QPalette::ToolTipBase, QColor(0x14, 0x15, 0x18));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, button);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, QColor(0xff, 0x6b, 0x6b));
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, QColor(0x10, 0x10, 0x14));
    p.setColor(QPalette::Light, QColor(0x50, 0x52, 0x5c));
    p.setColor(QPalette::Midlight, QColor(0x44, 0x46, 0x4e));
    p.setColor(QPalette::Mid, QColor(0x30, 0x32, 0x38));
    p.setColor(QPalette::Dark, QColor(0x16, 0x17, 0x1a));
    p.setColor(QPalette::Shadow, QColor(0x0c, 0x0c, 0x0e));
    p.setColor(QPalette::PlaceholderText, muted);
    p.setColor(QPalette::Disabled, QPalette::WindowText, muted);
    p.setColor(QPalette::Disabled, QPalette::Text, muted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
    p.setColor(QPalette::Disabled, QPalette::Highlight, QColor(0x3a, 0x3c, 0x44));
    QApplication::setPalette(p);

    // Rounded, roomy controls for dialogs and panels
    qApp->setStyleSheet(QStringLiteral(R"(
        QToolTip { color: #e8e9ec; background-color: #141518; border: 1px solid #4c9aff; padding: 4px 6px; border-radius: 4px; }
        QDialog { background-color: #2a2b30; }
        QPushButton, QToolButton { border-radius: 5px; }
        QPushButton { padding: 5px 14px; min-height: 20px; background-color: #3a3c44; border: 1px solid #4a4c56; }
        QPushButton:hover { background-color: #454852; border-color: #4c9aff; }
        QPushButton:pressed { background-color: #4c9aff; color: #101014; }
        QPushButton:default { border-color: #4c9aff; }
        QPushButton:disabled { color: #8b8e98; background-color: #303238; border-color: #3a3c44; }
        QToolButton:hover { background-color: #3a3c44; }
        QToolButton:checked, QToolButton:pressed { background-color: #4c9aff; color: #101014; }
        QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit { border: 1px solid #4a4c56; border-radius: 4px; padding: 3px 6px; background-color: #1b1c20; selection-background-color: #4c9aff; selection-color: #101014; }
        QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border-color: #4c9aff; }
        QComboBox QAbstractItemView { background-color: #1b1c20; border: 1px solid #4a4c56; selection-background-color: #4c9aff; selection-color: #101014; }
        QGroupBox { border: 1px solid #3a3c44; border-radius: 6px; margin-top: 10px; padding-top: 8px; }
        QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: #8b8e98; }
        QTabWidget::pane { border: 1px solid #3a3c44; border-radius: 4px; }
        QTabBar::tab { padding: 6px 14px; background: #232428; border: 1px solid #3a3c44; border-bottom: none; border-top-left-radius: 5px; border-top-right-radius: 5px; }
        QTabBar::tab:selected { background: #2a2b30; color: #4c9aff; }
        QMenuBar { background-color: #232428; }
        QMenuBar::item:selected { background-color: #3a3c44; border-radius: 4px; }
        QMenu { background-color: #25262b; border: 1px solid #3a3c44; padding: 4px; }
        QMenu::item { padding: 5px 26px 5px 22px; border-radius: 4px; }
        QMenu::item:selected { background-color: #4c9aff; color: #101014; }
        QMenu::separator { height: 1px; background: #3a3c44; margin: 4px 8px; }
        QToolBar { background-color: #232428; border: none; spacing: 3px; padding: 2px; }
        QStatusBar { background-color: #232428; }
        QDockWidget { titlebar-close-icon: none; }
        QScrollBar:vertical { background: #1b1c20; width: 12px; margin: 0; }
        QScrollBar::handle:vertical { background: #4a4c56; border-radius: 5px; min-height: 24px; margin: 2px; }
        QScrollBar::handle:vertical:hover { background: #5d606c; }
        QScrollBar:horizontal { background: #1b1c20; height: 12px; margin: 0; }
        QScrollBar::handle:horizontal { background: #4a4c56; border-radius: 5px; min-width: 24px; margin: 2px; }
        QScrollBar::handle:horizontal:hover { background: #5d606c; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
        QProgressBar { border: 1px solid #4a4c56; border-radius: 4px; text-align: center; background: #1b1c20; }
        QProgressBar::chunk { background-color: #4c9aff; border-radius: 3px; }
        QSlider::groove:horizontal { height: 4px; background: #3a3c44; border-radius: 2px; }
        QSlider::handle:horizontal { background: #4c9aff; width: 14px; margin: -6px 0; border-radius: 7px; }
        QCheckBox::indicator, QRadioButton::indicator { width: 15px; height: 15px; }
    )"));
}

Pencil2D::~Pencil2D()
{
    // with a std::unique_ptr member variable,
    // you need a non-default destructor to avoid compilation error.
}

Status Pencil2D::handleCommandLineOptions()
{
    CommandLineParser parser;
    parser.process(arguments());

#ifndef QT_DEBUG
    if (isInstanceOpen()) {
        return Status::SAFE;
    }
#endif

    QString inputPath = parser.inputPath();
    QStringList outputPaths = parser.outputPaths();

    if (outputPaths.isEmpty())
    {
        prepareGuiStartup(inputPath);
        return Status::OK;
    }

    // Can't construct the editor directly, need to make a main window instead because... reasons
    mainWindow.reset(new MainWindow2);
    CommandLineExporter exporter(mainWindow->mEditor);
    if (exporter.process(inputPath,
                         outputPaths,
                         parser.camera(),
                         parser.width(),
                         parser.height(),
                         parser.startFrame(),
                         parser.endFrame(),
                         parser.transparency()))
    {
        return Status::SAFE;
    }
    return Status::FAIL;
}

bool Pencil2D::isInstanceOpen()
{
    QDir appDir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("Pencil2D");
    appDir.mkpath(".");
    mProcessLock.reset(new QLockFile(appDir.absoluteFilePath("pencil2d-process.lock")));
    if (!mProcessLock->tryLock(10))
    {
        QMessageBox::StandardButton clickedButton = QMessageBox::warning(nullptr, tr("Warning"), tr("An instance of Pencil2D is already open. Running multiple instances of Pencil2D simultaneously is not recommended and could potentially result in data loss and other unexpected behavior."), QMessageBox::Close | QMessageBox::Open, QMessageBox::Close);
        if (clickedButton != QMessageBox::Open)
        {
            return true;
        }
    }
    return false;
}

bool Pencil2D::event(QEvent* event)
{
    if (event->type() == QEvent::FileOpen)
    {
        auto fileOpenEvent = dynamic_cast<QFileOpenEvent*>(event);
        Q_ASSERT(fileOpenEvent);
        emit openFileRequested(fileOpenEvent->file());
        return true;
    }
    return QApplication::event(event);
}

void Pencil2D::installTranslators()
{
    QSettings setting(PENCIL2D, PENCIL2D);
    QString userLocale = setting.value(SETTING_LANGUAGE).toString();
    QLocale locale = userLocale.isEmpty() ? QLocale::system() : QLocale(userLocale);
    QLocale::setDefault(locale);

#if QT_VERSION < QT_VERSION_CHECK(5, 14, 0)
    // In versions prior to 5.14, Qt's DOM implementation erroneously used
    // locale-dependent string conversion for double attributes (QTBUG-80068).
    // To work around this, we override the numeric locale category to use the
    // C locale.
    std::setlocale(LC_NUMERIC, "C");
#endif

    std::unique_ptr<QTranslator> qtTranslator(new QTranslator(this));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    if (qtTranslator->load(locale, "qt", "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
#else
    if (qtTranslator->load(locale, "qt", "_", QLibraryInfo::location(QLibraryInfo::TranslationsPath)))
#endif
    {
        installTranslator(qtTranslator.release());
    }

    std::unique_ptr<QTranslator> pencil2DTranslator(new QTranslator(this));
    if (pencil2DTranslator->load(locale, "pencil", "_", ":/i18n/"))
    {
        installTranslator(pencil2DTranslator.release());
    }
}

void Pencil2D::prepareGuiStartup(const QString& inputPath)
{
    PlatformHandler::configurePlatformSpecificSettings();

    mainWindow.reset(new MainWindow2);
    connect(this, &Pencil2D::openFileRequested, mainWindow.get(), &MainWindow2::openFile);
    mainWindow->show();

    mainWindow->openStartupFile(inputPath);
}
