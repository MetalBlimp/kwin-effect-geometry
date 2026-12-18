// SPDX-License-Identifier: GPL-3.0-or-later
#include "KCM.h"
#include "Config.h"

#include <KLocalizedString>
#include <QComboBox>
#include <QCheckBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QSpinBox>
#include <QSettings>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <cmath>
#include <QStandardPaths>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QUuid>
#include <QMap>
#include <QLineEdit>
#include <QScrollArea>
#include <QGuiApplication>
#include <QScreen>
#include <QTabWidget>
#include <QVBoxLayout>

namespace CrtTrinitron
{

namespace
{
QDoubleSpinBox *dbl(const QString &name, double mn, double mx, double step)
{
    auto *s = new QDoubleSpinBox();
    s->setObjectName(name);
    s->setRange(mn, mx);
    s->setSingleStep(step);
    s->setDecimals(step < 0.01 ? 3 : 2);
    return s;
}
QFrame *hsep()
{
    auto *f = new QFrame();
    f->setFrameShape(QFrame::HLine);
    f->setFrameShadow(QFrame::Sunken);
    return f;
}
}

KCM::KCM(QObject *parent, const KPluginMetaData &args)
    : KCModule(parent, args)
{
    // CRT_KCM_TABBED_LAYOUT_V1
    // Keep existing kcfg bindings intact.
    auto *rootLayout = new QVBoxLayout(widget());
    rootLayout->setContentsMargins(0, 0, 0, 0);

    auto *tabs = new QTabWidget(widget());
    rootLayout->addWidget(tabs);

    const auto makePage = [tabs](const QString &label) -> QFormLayout * {
        auto *scroll = new QScrollArea(tabs);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);

        auto *page = new QWidget(scroll);
        auto *layout = new QFormLayout(page);
        layout->setContentsMargins(12, 12, 12, 12);
        layout->setFieldGrowthPolicy(
            QFormLayout::AllNonFixedFieldsGrow
        );

        scroll->setWidget(page);
        tabs->addTab(scroll, label);

        return layout;
    };

    // CRT_OUTPUT_SELECTOR_V1
    auto *displaysForm = makePage(i18n("Displays"));

    auto *outputSelector = new QComboBox;
    outputSelector->setObjectName(
        QStringLiteral("kcfg_TargetOutput")
    );

    // Store connector names, not combo-box indices.
    outputSelector->setEditable(true);
    outputSelector->setInsertPolicy(QComboBox::NoInsert);
    outputSelector->setMinimumContentsLength(16);

    outputSelector->setProperty(
        "kcfg_property",
        QByteArrayLiteral("currentText")
    );

    // Explicitly notify KDE when the selected output changes.
    outputSelector->setProperty(
        "kcfg_propertyNotify",
        QByteArray(SIGNAL(currentTextChanged(QString)))
    );

    for (QScreen *screen : QGuiApplication::screens()) {
        const QString name = screen->name();
        if (!name.isEmpty() &&
            outputSelector->findText(name) < 0) {
            outputSelector->addItem(name);
        }
    }

    // Preserve saved selections when a display is disconnected.
    const QString savedOutput =
        Config::targetOutput();

    if (!savedOutput.isEmpty() &&
        outputSelector->findText(savedOutput) < 0) {
        outputSelector->addItem(savedOutput);
    }

    connect(
        outputSelector,
        &QComboBox::currentTextChanged,
        this,
        [this](const QString &) {
            markAsChanged();
        }
    );

    displaysForm->addRow(
        i18n("Apply correction to:"),
        outputSelector
    );

    auto *outputHint = new QLabel(
        i18n("Select one display. The geometry correction "
             "will only affect that output. The connector "
             "name can also be entered manually.")
    );
    outputHint->setWordWrap(true);
    displaysForm->addRow(outputHint);

    auto *profilesForm = makePage(i18n("Profiles"));
    auto *geometryForm = makePage(i18n("Geometry"));
    auto *form = geometryForm;
    form->addRow(new QLabel(i18n("Image placement")));
    form->addRow(i18n("Rotation (degrees, clockwise):"),
                 dbl(QStringLiteral("kcfg_RotationDegrees"),
                     -15.0, 15.0, 0.01));
    form->addRow(i18n("Rotation center X:"),
                 dbl(QStringLiteral("kcfg_RotationCenterX"),
                     0.0, 1.0, 0.01));
    form->addRow(i18n("Rotation center Y:"),
                 dbl(QStringLiteral("kcfg_RotationCenterY"),
                     0.0, 1.0, 0.01));

    form->addRow(i18n("Horizontal position:"),
                 dbl(QStringLiteral("kcfg_HorizontalPosition"), -0.5, 0.5, 0.001));
    form->addRow(i18n("Vertical position:"),
                 dbl(QStringLiteral("kcfg_VerticalPosition"), -0.5, 0.5, 0.001));
    form->addRow(i18n("Horizontal size:"),
                 dbl(QStringLiteral("kcfg_HorizontalSize"), 0.5, 1.5, 0.005));
    form->addRow(i18n("Vertical size:"),
                 dbl(QStringLiteral("kcfg_VerticalSize"), 0.5, 1.5, 0.005));

    form->addRow(new QLabel(i18n("Independent half-image extents (1.000 = unchanged)")));
    form->addRow(i18n("Left extent:"),
                 dbl(QStringLiteral("kcfg_LeftExtent"), 0.75, 1.25, 0.005));
    form->addRow(i18n("Right extent:"),
                 dbl(QStringLiteral("kcfg_RightExtent"), 0.75, 1.25, 0.005));
    form->addRow(i18n("Top extent:"),
                 dbl(QStringLiteral("kcfg_TopExtent"), 0.75, 1.25, 0.005));
    form->addRow(i18n("Bottom extent:"),
                 dbl(QStringLiteral("kcfg_BottomExtent"), 0.75, 1.25, 0.005));


    form->addRow(hsep());
    form->addRow(
        new QLabel(i18n("Skew and trapezoid"))
    );

    const auto makeCorrectionSpin = [](const QString &name) {
        auto *spin = new QDoubleSpinBox;
        spin->setObjectName(name);
        spin->setRange(-25.0, 25.0);
        spin->setDecimals(1);
        spin->setSingleStep(0.1);
        spin->setSuffix(QStringLiteral(" %"));
        return spin;
    };

    form->addRow(
        i18n("Horizontal skew:"),
        makeCorrectionSpin(QStringLiteral("kcfg_HorizontalSkewPercent"))
    );

    form->addRow(
        i18n("Vertical skew:"),
        makeCorrectionSpin(QStringLiteral("kcfg_VerticalSkewPercent"))
    );

    form->addRow(
        i18n("Horizontal trapezoid:"),
        makeCorrectionSpin(QStringLiteral("kcfg_HorizontalTrapezoidPercent"))
    );

    form->addRow(
        i18n("Vertical trapezoid:"),
        makeCorrectionSpin(QStringLiteral("kcfg_VerticalTrapezoidPercent"))
    );

    form->addRow(hsep());
    form->addRow(new QLabel(i18n("Image insets")));

    auto *imageInsetsEnabled =
        new QCheckBox(i18n("Enable four-sided image insets"));
    imageInsetsEnabled->setObjectName(
        QStringLiteral("kcfg_ImageInsetsEnabled")
    );
    form->addRow(imageInsetsEnabled);

    const auto makeInsetSpin = [](const QString &name) {
        auto *spin = new QDoubleSpinBox;
        spin->setObjectName(name);
        spin->setRange(0.0, 25.0);
        spin->setDecimals(1);
        spin->setSingleStep(0.1);
        spin->setSuffix(QStringLiteral(" %"));
        return spin;
    };

    form->addRow(
        i18n("Left inset:"),
        makeInsetSpin(QStringLiteral("kcfg_InsetLeftPercent"))
    );
    form->addRow(
        i18n("Right inset:"),
        makeInsetSpin(QStringLiteral("kcfg_InsetRightPercent"))
    );
    form->addRow(
        i18n("Top inset:"),
        makeInsetSpin(QStringLiteral("kcfg_InsetTopPercent"))
    );
    form->addRow(
        i18n("Bottom inset:"),
        makeInsetSpin(QStringLiteral("kcfg_InsetBottomPercent"))
    );

    form->addRow(hsep());
    form->addRow(new QLabel(i18n("Edge curvature")));
    auto *linkEdges = new QCheckBox(i18n("Link all edges"));
    linkEdges->setObjectName(QStringLiteral("kcfg_LinkEdges"));
    form->addRow(linkEdges);

    auto *top = dbl(QStringLiteral("kcfg_TopCurvature"), -0.4, 0.4, 0.01);
    auto *bottom = dbl(QStringLiteral("kcfg_BottomCurvature"), -0.4, 0.4, 0.01);
    auto *left = dbl(QStringLiteral("kcfg_LeftCurvature"), -0.4, 0.4, 0.01);
    auto *right = dbl(QStringLiteral("kcfg_RightCurvature"), -0.4, 0.4, 0.01);
    form->addRow(i18n("Top:"), top);
    form->addRow(i18n("Bottom:"), bottom);
    form->addRow(i18n("Left:"), left);
    form->addRow(i18n("Right:"), right);

    auto syncEdges = [=](QDoubleSpinBox *source) {
        if (!linkEdges->isChecked()) return;
        for (auto *target : {top, bottom, left, right}) {
            if (target != source) {
                target->setValue(source->value());
            }
        }
    };
    for (auto *control : {top, bottom, left, right}) {
        connect(control, qOverload<double>(&QDoubleSpinBox::valueChanged),
                this, [=](double) { syncEdges(control); });
    }
    connect(linkEdges, &QCheckBox::toggled, this, [=](bool linked) {
        if (linked) syncEdges(top);
    });

    form->addRow(hsep());
    form->addRow(new QLabel(i18n("Corner radius")));
    auto *linkCorners = new QCheckBox(i18n("Link all corners"));
    linkCorners->setObjectName(QStringLiteral("kcfg_LinkCorners"));
    form->addRow(linkCorners);

    auto *tl = dbl(QStringLiteral("kcfg_TopLeftRadius"), 0.0, 0.25, 0.005);
    auto *tr = dbl(QStringLiteral("kcfg_TopRightRadius"), 0.0, 0.25, 0.005);
    auto *bl = dbl(QStringLiteral("kcfg_BottomLeftRadius"), 0.0, 0.25, 0.005);
    auto *br = dbl(QStringLiteral("kcfg_BottomRightRadius"), 0.0, 0.25, 0.005);
    form->addRow(i18n("Top left:"), tl);
    form->addRow(i18n("Top right:"), tr);
    form->addRow(i18n("Bottom left:"), bl);
    form->addRow(i18n("Bottom right:"), br);

    auto syncCorners = [=](QDoubleSpinBox *source) {
        if (!linkCorners->isChecked()) return;
        for (auto *target : {tl, tr, bl, br}) {
            if (target != source) {
                target->setValue(source->value());
            }
        }
    };
    for (auto *control : {tl, tr, bl, br}) {
        connect(control, qOverload<double>(&QDoubleSpinBox::valueChanged),
                this, [=](double) { syncCorners(control); });
    }
    connect(linkCorners, &QCheckBox::toggled, this, [=](bool linked) {
        if (linked) syncCorners(tl);
    });

    addConfig(Config::self(), widget());

    // CRT_PROFILE_MANAGER_V1
    const QString profileFile =
        QStandardPaths::writableLocation(
            QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/kwin-crt-profiles.ini");

    using Values = QMap<QString, QVariant>;

    const auto settingsWidgets = [this]() {
        QList<QWidget *> result;
        for (auto *w : widget()->findChildren<QWidget *>()) {
            if (!w->objectName().startsWith(QStringLiteral("kcfg_")))
                continue;
            if (qobject_cast<QDoubleSpinBox *>(w) ||
                qobject_cast<QSpinBox *>(w) ||
                qobject_cast<QCheckBox *>(w) ||
                qobject_cast<QComboBox *>(w))
                result.append(w);
        }
        return result;
    };

    const auto snapshot = [settingsWidgets]() {
        Values values;
        for (auto *w : settingsWidgets()) {
            QVariant v;
            if (auto *x = qobject_cast<QDoubleSpinBox *>(w))
                v = x->value();
            else if (auto *x = qobject_cast<QSpinBox *>(w))
                v = x->value();
            else if (auto *x = qobject_cast<QCheckBox *>(w))
                v = x->isChecked();
            else if (auto *x = qobject_cast<QComboBox *>(w))
                v = x->currentIndex();
            values[w->objectName()] = v;
        }
        return values;
    };

    const auto loadValues = [this, settingsWidgets](const Values &values) {
        for (auto *w : settingsWidgets()) {
            auto it = values.constFind(w->objectName());
            if (it == values.cend())
                continue;

            const QSignalBlocker blocker(w);
            const QVariant &v = it.value();

            if (auto *x = qobject_cast<QDoubleSpinBox *>(w))
                x->setValue(v.toDouble());
            else if (auto *x = qobject_cast<QSpinBox *>(w))
                x->setValue(v.toInt());
            else if (auto *x = qobject_cast<QCheckBox *>(w))
                x->setChecked(v.toBool());
            else if (auto *x = qobject_cast<QComboBox *>(w))
                x->setCurrentIndex(v.toInt());
        }

        // Update KDE's Apply/Reset state.
        widgetChanged();
    };

    const auto readProfile = [profileFile](const QString &id) {
        Values values;
        QSettings cfg(profileFile, QSettings::IniFormat);
        cfg.beginGroup(QStringLiteral("Profiles/") + id
                       + QStringLiteral("/Values"));
        for (const auto &key : cfg.allKeys())
            values[key] = cfg.value(key);
        return values;
    };

    const auto writeProfile = [this, profileFile](
        const QString &id, const QString &name, const Values &values) {
        QSettings cfg(profileFile, QSettings::IniFormat);
        cfg.beginGroup(QStringLiteral("Profiles/") + id);
        cfg.remove(QString());
        cfg.setValue(QStringLiteral("Name"), name);
        cfg.beginGroup(QStringLiteral("Values"));

        for (auto it = values.cbegin(); it != values.cend(); ++it)
            cfg.setValue(it.key(), it.value());

        cfg.sync();
        if (cfg.status() != QSettings::NoError) {
            QMessageBox::warning(widget(), i18n("Profiles"),
                                 i18n("Unable to save profile."));
            return false;
        }
        return true;
    };

    auto *selector = new QComboBox;
    profilesForm->addRow(i18n("Saved profile:"), selector);

    const auto refresh = [selector, profileFile](
        const QString &preferred = QString()) {
        const QString previous = preferred.isEmpty()
            ? selector->currentData().toString() : preferred;
        const QSignalBlocker blocker(selector);
        selector->clear();

        QSettings cfg(profileFile, QSettings::IniFormat);
        cfg.beginGroup(QStringLiteral("Profiles"));

        QMap<QString, QString> entries;
        for (const auto &id : cfg.childGroups()) {
            QString name = cfg.value(id + QStringLiteral("/Name")).toString();
            if (!name.isEmpty())
                entries[name] = id;
        }
        for (auto it = entries.cbegin(); it != entries.cend(); ++it)
            selector->addItem(it.key(), it.value());

        int index = selector->findData(previous);
        if (index >= 0)
            selector->setCurrentIndex(index);
    };

    const auto requestName = [this, profileFile](
        const QString &suggestion, const QString &exclude = QString()) {
        bool ok = false;
        QString name = QInputDialog::getText(
            widget(), i18n("Profile name"), i18n("Name:"),
            QLineEdit::Normal, suggestion, &ok).trimmed();

        if (!ok || name.isEmpty())
            return QString();

        QSettings cfg(profileFile, QSettings::IniFormat);
        cfg.beginGroup(QStringLiteral("Profiles"));
        for (const auto &id : cfg.childGroups()) {
            if (id != exclude &&
                cfg.value(id + QStringLiteral("/Name")).toString()
                    .compare(name, Qt::CaseInsensitive) == 0) {
                QMessageBox::warning(
                    widget(), i18n("Profiles"),
                    i18n("A profile with that name already exists."));
                return QString();
            }
        }
        return name;
    };

    auto *buttons = new QWidget;
    auto *actions = new QHBoxLayout(buttons);
    actions->setContentsMargins(0, 0, 0, 0);

    auto *saveButton = new QPushButton(i18n("Save New"));
    auto *loadButton = new QPushButton(i18n("Load"));
    auto *renameButton = new QPushButton(i18n("Rename"));
    auto *duplicateButton = new QPushButton(i18n("Duplicate"));
    auto *deleteButton = new QPushButton(i18n("Delete"));

    for (auto *b : {saveButton, loadButton, renameButton,
                     duplicateButton, deleteButton})
        actions->addWidget(b);

    profilesForm->addRow(buttons);

    // CRT_PROFILE_UPDATE_V1
    auto *updateButton =
        new QPushButton(i18n("Update Selected Profile"));

    profilesForm->addRow(updateButton);

    auto *fileButtons = new QWidget;
    auto *fileActions = new QHBoxLayout(fileButtons);
    fileActions->setContentsMargins(0, 0, 0, 0);

    auto *importButton = new QPushButton(i18n("Import..."));
    auto *exportButton = new QPushButton(i18n("Export..."));

    fileActions->addWidget(importButton);
    fileActions->addWidget(exportButton);
    fileActions->addStretch();

    profilesForm->addRow(fileButtons);

    auto *note = new QLabel(i18n(
        "Profiles are saved separately. Loading a profile changes "
        "the controls, but does not activate settings until Apply."));
    note->setWordWrap(true);
    profilesForm->addRow(note);

    refresh();


    // CRT_PROFILE_IMPORT_EXPORT_V1

    connect(exportButton, &QPushButton::clicked, this, [=, this] {
        const QString id = selector->currentData().toString();
        if (id.isEmpty())
            return;

        const Values values = readProfile(id);
        if (values.isEmpty()) {
            QMessageBox::warning(widget(), i18n("Export Geometry profile"),
                                 i18n("The selected profile is empty."));
            return;
        }

        const QString path = QFileDialog::getSaveFileName(
            widget(),
            i18n("Export Geometry profile"),
            QDir::homePath() + QStringLiteral("/geometry-profile.crtprofile.ini"),
            i18n("Geometry profile (*.crtprofile.ini)"));

        if (path.isEmpty())
            return;

        QSettings out(path, QSettings::IniFormat);
        out.clear();
        out.setValue(QStringLiteral("CRTProfileVersion"), 1);
        out.setValue(QStringLiteral("Name"), selector->currentText());
        out.beginGroup(QStringLiteral("Values"));

        for (auto it = values.cbegin(); it != values.cend(); ++it)
            out.setValue(it.key(), it.value());

        out.endGroup();
        out.sync();

        if (out.status() != QSettings::NoError)
            QMessageBox::warning(widget(), i18n("Export Geometry profile"),
                                 i18n("Unable to export the profile."));
    });

    connect(importButton, &QPushButton::clicked, this, [=, this] {
        const QString path = QFileDialog::getOpenFileName(
            widget(),
            i18n("Import Geometry profile"),
            QDir::homePath(),
            i18n("Geometry profile (*.crtprofile.ini)"));

        if (path.isEmpty())
            return;

        const QFileInfo info(path);
        if (!info.isFile() || info.size() > 131072) {
            QMessageBox::warning(widget(), i18n("Import Geometry profile"),
                                 i18n("Invalid or oversized profile file."));
            return;
        }

        QSettings in(path, QSettings::IniFormat);
        if (in.status() != QSettings::NoError ||
            in.value(QStringLiteral("CRTProfileVersion")).toInt() != 1) {
            QMessageBox::warning(widget(), i18n("Import Geometry profile"),
                                 i18n("Unsupported Geometry profile format."));
            return;
        }

        QString suggested = in.value(QStringLiteral("Name")).toString();
        if (suggested.trimmed().isEmpty())
            suggested = info.completeBaseName();

        in.beginGroup(QStringLiteral("Values"));

        const QStringList savedKeys = in.childKeys();
        const Values expected = snapshot();
        Values imported = expected;
        bool valid = true;

        // Reject settings that this version does not recognize.
        for (const QString &key : savedKeys) {
            if (!expected.contains(key)) {
                valid = false;
                break;
            }
        }

        for (auto *w : settingsWidgets()) {
            const QString key = w->objectName();

            if (!valid)
                break;

            if (!savedKeys.contains(key)) {
                // Version-1 profiles created before independent extents
                // were added default those settings to neutral geometry.
                const bool optionalExtent =
                    key == QStringLiteral("kcfg_LeftExtent") ||
                    key == QStringLiteral("kcfg_RightExtent") ||
                    key == QStringLiteral("kcfg_TopExtent") ||
                    key == QStringLiteral("kcfg_BottomExtent");

                if (optionalExtent) {
                    imported[key] = 1.0;
                    continue;
                }

                valid = false;
                break;
            }

            const QVariant v = in.value(key);
            bool ok = true;

            if (auto *x = qobject_cast<QDoubleSpinBox *>(w)) {
                const double number = v.toDouble(&ok);
                valid = ok && std::isfinite(number) &&
                        number >= x->minimum() &&
                        number <= x->maximum();
            } else if (auto *x = qobject_cast<QSpinBox *>(w)) {
                const int number = v.toInt(&ok);
                valid = ok && number >= x->minimum() &&
                        number <= x->maximum();
            } else if (auto *x = qobject_cast<QComboBox *>(w)) {
                const int index = v.toInt(&ok);
                valid = ok && index >= 0 && index < x->count();
            } else if (qobject_cast<QCheckBox *>(w)) {
                const QString value = v.toString().toLower();
                valid = value == QStringLiteral("true") ||
                        value == QStringLiteral("false") ||
                        value == QStringLiteral("1") ||
                        value == QStringLiteral("0");
            }

            if (!valid)
                break;

            imported[key] = v;
        }

        in.endGroup();

        if (!valid || imported.size() != expected.size()) {
            QMessageBox::warning(
                widget(), i18n("Import Geometry profile"),
                i18n("The profile has missing, unknown, or invalid settings."));
            return;
        }

        const QString name = requestName(suggested);
        if (name.isEmpty())
            return;

        const QString id =
            QUuid::createUuid().toString(QUuid::WithoutBraces);

        if (writeProfile(id, name, imported))
            refresh(id);
    });

    connect(saveButton, &QPushButton::clicked, this, [=, this] {
        QString name = requestName(i18n("New Geometry profile"));
        if (name.isEmpty()) return;

        QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (writeProfile(id, name, snapshot()))
            refresh(id);
    });

    connect(updateButton, &QPushButton::clicked, this,
            [this, selector, writeProfile, snapshot, refresh] {
        const QString id = selector->currentData().toString();

        if (id.isEmpty()) {
            QMessageBox::information(
                widget(),
                i18n("Profiles"),
                i18n("Select a profile to update.")
            );
            return;
        }

        const QString name = selector->currentText();

        if (QMessageBox::question(
                widget(),
                i18n("Update profile"),
                i18n("Replace the saved settings of '%1' "
                     "with the current settings?", name),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No
            ) != QMessageBox::Yes) {
            return;
        }

        if (writeProfile(id, name, snapshot()))
            refresh(id);
    });

    connect(loadButton, &QPushButton::clicked, this, [=, this] {
        QString id = selector->currentData().toString();
        if (id.isEmpty()) return;

        if (managedWidgetChangeState() &&
            QMessageBox::question(
                widget(), i18n("Load profile"),
                i18n("Discard current unsaved changes?"))
                != QMessageBox::Yes)
            return;

        loadValues(readProfile(id));
    });

    connect(renameButton, &QPushButton::clicked, this, [=, this] {
        QString id = selector->currentData().toString();
        if (id.isEmpty()) return;

        QString name = requestName(selector->currentText(), id);
        if (name.isEmpty()) return;

        QSettings cfg(profileFile, QSettings::IniFormat);
        cfg.setValue(QStringLiteral("Profiles/") + id
                     + QStringLiteral("/Name"), name);
        cfg.sync();

        if (cfg.status() == QSettings::NoError)
            refresh(id);
        else
            QMessageBox::warning(widget(), i18n("Profiles"),
                                 i18n("Unable to rename profile."));
    });

    connect(duplicateButton, &QPushButton::clicked, this, [=, this] {
        QString id = selector->currentData().toString();
        if (id.isEmpty()) return;

        QString name = requestName(selector->currentText() + i18n(" copy"));
        if (name.isEmpty()) return;

        QString newId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (writeProfile(newId, name, readProfile(id)))
            refresh(newId);
    });

    connect(deleteButton, &QPushButton::clicked, this, [=, this] {
        QString id = selector->currentData().toString();
        if (id.isEmpty()) return;

        if (QMessageBox::question(
                widget(), i18n("Delete profile"),
                i18n("Delete '%1' permanently?", selector->currentText()))
                != QMessageBox::Yes)
            return;

        QSettings cfg(profileFile, QSettings::IniFormat);
        cfg.remove(QStringLiteral("Profiles/") + id);
        cfg.sync();

        if (cfg.status() == QSettings::NoError)
            refresh();
        else
            QMessageBox::warning(widget(), i18n("Profiles"),
                                 i18n("Unable to delete profile."));
    });


    // When loaded linked, use the first control as the common starting value.
    if (linkEdges->isChecked()) {
        bottom->setValue(top->value());
        left->setValue(top->value());
        right->setValue(top->value());
    }
    if (linkCorners->isChecked()) {
        tr->setValue(tl->value());
        bl->setValue(tl->value());
        br->setValue(tl->value());
    }
}

void KCM::save()
{
    KCModule::save();
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"), QStringLiteral("reconfigureEffect"));
    msg << QStringLiteral("kwin_effect_crt");
    QDBusConnection::sessionBus().send(msg);
}

}
