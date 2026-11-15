#include <KCModule>
#include <KCModuleLoader>
#include <KPluginMetaData>

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDebug>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);

    if (argc != 2) {
        qCritical() << "Expected absolute KCM plugin path";
        return 1;
    }

    const KPluginMetaData metadata(QString::fromLocal8Bit(argv[1]));

    if (!metadata.isValid()) {
        qCritical() << "Invalid KCM metadata:" << argv[1];
        return 1;
    }

    QDialog dialog;
    dialog.setWindowTitle(QStringLiteral("CRT Settings — Nested Test"));
    dialog.resize(520, 750);

    auto *layout = new QVBoxLayout(&dialog);
    // The KCM owns the layout of its page widget.
    // Keep that separate from the dialog's button layout.
    auto *page = new QWidget(&dialog);
    auto *module = KCModuleLoader::loadModule(metadata, page);

    if (!module) {
        qCritical() << "Failed to load CRT KCM";
        return 1;
    }

    auto *scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(module->widget());
    layout->addWidget(scroll, 1);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Apply |
        QDialogButtonBox::Reset |
        QDialogButtonBox::Close
    );

    layout->addWidget(buttons);

    QObject::connect(
        buttons->button(QDialogButtonBox::Apply),
        &QPushButton::clicked,
        module,
        [module]() { module->save(); }
    );

    QObject::connect(
        buttons->button(QDialogButtonBox::Reset),
        &QPushButton::clicked,
        module,
        [module]() { module->load(); }
    );

    QObject::connect(
        buttons,
        &QDialogButtonBox::rejected,
        &dialog,
        &QDialog::reject
    );

    module->load();
    dialog.show();

    return app.exec();
}
