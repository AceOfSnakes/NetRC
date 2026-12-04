/*
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "debug.h"
#include <QCheckBox>
#include <QListWidget>
#include <QClipboard>
#include <QShortcut>
#include <QMetaEnum>
#include <QDateTime>
#include <QStringListModel>
#include <QStandardItem>
#include "ui_debug.h"

Debug::Debug(DeviceInterface *deviceInterface, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::Debug) {

    devInterface = deviceInterface;
    ui->setupUi(this);
    setWindowTitle(qApp->applicationName() + " RX/TX Console");

    connect(ui->displayAllCheckBox, SIGNAL(stateChanged(int)), this, SLOT(switchAll(int)));
    connect(ui->eraseDebugOutput, SIGNAL(clicked()), this, SLOT(cleanDebugOutput()));
    connect(ui->pauseButton, SIGNAL(clicked()), this, SLOT(pauseClicked()));
    connect(ui->maxLines, SIGNAL(editingFinished()), this, SLOT(changeMaxLines()));
    connect(ui->commandLine, SIGNAL(editingFinished()), this, SLOT(sendCommand()));
    connect(ui->sendButton, SIGNAL(clicked()), this, SLOT(sendCommand()));
    connect(ui->clearCommandLineButton, SIGNAL(clicked()), this, SLOT(clearCommandLine()));

    ui->maxLines->setText("500");

    foreach(QPushButton *action, this->findChildren<QPushButton*>(
                                      Qt::FindChildrenRecursively)) {
        originalIcons.insert(action->objectName(),action->icon());
    }

    QMetaEnum colorMetaData = QMetaEnum::fromType<Color>();
    QRegularExpression regex("ColorLabel$");
    foreach(QLabel *label, this->findChildren<QLabel*>(regex, Qt::FindChildrenRecursively)) {
        QString color = label->objectName().split("ColorLabel").at(0);
        bool ok = false;
        Color m = Color(colorMetaData.keyToValue(color.toUtf8().constData(), &ok));
        label->setStyleSheet(QString("QLabel{ color : ")
                                 .append(mapColored.value(m).name())
                                 .append("}"));
    }

    //ui->cryptCheckBox->setIcon(QIcon::fromTheme("object-locked")); // or a resource icon ":/icons/key.svg"
    //ui->cryptCheckBox->setIconSize(QSize(12, 12));
    this->setWindowFlags(windowFlags() &(~Qt::WindowMinMaxButtonsHint));

    changeMaxLines();

    adjustSize();

    setMaximumSize(minimumSize());

    QFont font = ui->listWidget->font();
    font.setFamily("Courier new");

    font.setStyleHint(QFont::Monospace, QFont::ForceOutline);
    //ui->textEdit->setFont(font);
    ui->listWidget->setFont(font);

    QSettings sets(qApp->organizationName(), qApp->applicationName());
    sets.beginGroup("global");
    sets.setValue("debugEnabled", true);
    sets.endGroup();

    // 1. Allow selecting multiple rows (Shift+Click / Ctrl+Click)

    ui->listWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);

    // 2. Bind Ctrl+C (or Cmd+C on macOS) to copy selected items
    QShortcut *copyShortcut = new QShortcut(QKeySequence::Copy, ui->listWidget);
    copyShortcut->setContext(Qt::WidgetWithChildrenShortcut);

    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        QStringList selectedTexts;
        for (int i = 0; i < ui->listWidget->count(); ++i) {
            QListWidgetItem *item = ui->listWidget->item(i);
            if (item->isSelected()) {
                // Example if you used QLabel:
                if (QLabel *label = qobject_cast<QLabel*>(ui->listWidget->itemWidget(item))) {
                    selectedTexts << label->text();
                } else {
                    selectedTexts << item->text();
                }
            }
        }
        if (!selectedTexts.isEmpty()) {
            QApplication::clipboard()->setText(selectedTexts.join("\n"));
        }
    });
}

Debug::~Debug() {
    QSettings sets(qApp->organizationName(), qApp->applicationName());
    sets.beginGroup("global");
    sets.setValue("debugEnabled", false);
    sets.endGroup();

    delete ui;
}

bool Debug::isRqNotDisplayed(const QString str) {

    Qt::CaseSensitivity caseSensitivity = ui->ignoreCaseCheck->isChecked() ?
                                              Qt::CaseInsensitive :
                                              Qt::CaseSensitive;
    return pause ||
           ((!ui->rqRegex->text().isEmpty()) ?
                         !str.contains(ui->rqRegex->text(), caseSensitivity) :
                         (!ui->pingRq->isChecked() &&
                          devInterface->pingCommands.contains(str)));
}

bool Debug::isRsNotDisplayed(const QString str) {

        Qt::CaseSensitivity caseSensitivity = ui->ignoreCaseCheck->isChecked() ?
                                              Qt::CaseInsensitive :
                                              Qt::CaseSensitive;

        return pause ||
           ((!ui->rsRegex->text().isEmpty()) ?
                         !str.contains(ui->rsRegex->text(), caseSensitivity) :
                         (!ui->timeRs->isChecked() && devInterface->isTimeRs(str)) ||
                         (!ui->pingRs->isChecked() && devInterface->isPingRs(str)) ||
                         (!ui->deviceRs->isChecked() && devInterface->isDeviceIdRs(str)));
}

QWidget *Debug::createColoredWidget(QString & str, Color color){
    QLabel *ret = new QLabel(str);
    QColor messageColor;

    messageColor = mapColored.value(color);
    ret->setStyleSheet(QString("QLabel { color : ")
                            .append(messageColor.name())
                            .append("}"));

    //ret->setStyleSheet(QString("QLabel {color : ").append(messageColor.toRgb()).append("; }"));
    return ret;
}

void Debug::display(const Color color, const QString str, bool crypted) {
    QString htmlColor;
    QString circ = mapNonColored.value(color);;
    Color xcolor = color;

    if(crypted && !ui->cryptCheckBox->isChecked()) {
        return;
    }

    QString data =
        QDateTime::currentDateTime()
                       .time()
                       .toString("HH:mm:ss:zzz")
                       .append(" ")
                       .append(QString(circ)
                                   .append(crypted ? QString(" ⚿").append(
                                                         str.startsWith("\n") ? "" : "\n")
                                                   : " ")
                                   .append(str));
    auto list = data.split("\n");
    foreach (auto dat, list) {
        QLabel *label = new QLabel(dat);
        label->setTextFormat(Qt::PlainText);
        label->setStyleSheet(QString("QLabel { color : %1; }")
                                 .arg(mapColored.value(xcolor).name()));
        label->setFont(ui->listWidget->font());
        QListWidgetItem *item = new QListWidgetItem();
        item->setSizeHint(label->sizeHint());
        ui->listWidget->addItem(item);
        ui->listWidget->setItemWidget(item, label);

    }
    //ui->textEdit->append(data);


    while (ui->listWidget->count() > ui->maxLines->text().toInt()) {
        delete ui->listWidget->takeItem(0);
    }
    ui->listWidget->scrollToBottom();

}

void Debug::read(const QString str, bool crypted) {
    if(isRsNotDisplayed(str)) { return; }
    display(inbound, str, crypted);
}

void Debug::writeArray(const QByteArray array, bool crypted) {
    QString rq = Crypto::arrayToString(array);
    if(isRqNotDisplayed(rq)) { return; }
    display(outbound, rq, crypted);
}

void Debug::readArray(const QByteArray array, bool crypted) {
    QString rs = Crypto::arrayToString(array);
    if(isRqNotDisplayed(rs)) { return; }
    display(inbound, rs, crypted);
}

void Debug::write(const QString str, bool crypted) {
    if(isRqNotDisplayed(str)) { return; }
    display(outbound, str, crypted);
}

void Debug::error(const QString str, bool crypted) {
    display(alert, str, crypted);
}

void Debug::warn(const QString str, bool crypted) {
    if(pause) return;
    display(information, str, crypted);
}

void Debug::pauseClicked() {
    pause = !pause;
    if(pause) {
        ui->pauseButton->setIcon(QIcon(":/images/nav/play/play.png"));
    } else {
        ui->pauseButton->setIcon(QIcon(":/images/nav/play/pause.png"));
    }
    originalIcons.insert(ui->pauseButton->objectName(), ui->pauseButton->icon());
    emit(iconChanged(*ui->pauseButton));
}

void Debug::cleanDebugOutput() {
    //
    ui->listWidget->clear();
}

void Debug::sendCommand() {
    emit send(ui->commandLine->text());
}

void Debug::clearCommandLine() {
    ui->commandLine->setText("");
}

void Debug::changeMaxLines() {
    //ui->textEdit->document()->setMaximumBlockCount(ui->maxLines->text().toInt());
}

void Debug::switchAll(int checkBoxStatus) {
    foreach(QCheckBox* checkBox, ui->groupBox->findChildren<QCheckBox*>(
                QRegularExpression(""),
                Qt::FindChildrenRecursively)) {
        checkBox->setChecked(checkBoxStatus!= 0);
    }
}
