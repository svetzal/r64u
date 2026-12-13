#include "qmessageboxrelocationprompt.h"

#include <QMessageBox>
#include <QPushButton>

#include <utility>

QMessageBoxRelocationPrompt::QMessageBoxRelocationPrompt(QWidget *parent) : parent_(parent) {}

void QMessageBoxRelocationPrompt::ask(const QString &deviceName, const QString &newAddress,
                                      std::function<void(bool accepted)> onAnswer)
{
    dismiss();

    auto *box = new QMessageBox(parent_);
    box->setWindowTitle(QObject::tr("Device Has a New Address"));
    box->setIcon(QMessageBox::Question);
    box->setTextFormat(Qt::PlainText);  // the name is the device's own words
    box->setText(
        QObject::tr("%1 now has the address %2. Connect there?").arg(deviceName, newAddress));
    box->setInformativeText(QObject::tr("r64u will use this address from now on."));
    const QPushButton *connectButton =
        box->addButton(QObject::tr("Connect"), QMessageBox::AcceptRole);
    box->addButton(QObject::tr("Not Now"), QMessageBox::RejectRole);

    QObject::connect(box, &QMessageBox::finished, box,
                     [box, connectButton, onAnswer = std::move(onAnswer)]() {
                         box->deleteLater();
                         onAnswer(box->clickedButton() == connectButton);
                     });
    box_ = box;
    box->open();
}

void QMessageBoxRelocationPrompt::dismiss()
{
    QMessageBox *box = box_;
    box_ = nullptr;
    if (box && box->isVisible()) {
        QObject::disconnect(box, &QMessageBox::finished, nullptr, nullptr);
        box->close();
        box->deleteLater();
    }
}
