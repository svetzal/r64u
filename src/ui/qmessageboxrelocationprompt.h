#ifndef QMESSAGEBOXRELOCATIONPROMPT_H
#define QMESSAGEBOXRELOCATIONPROMPT_H

#include "services/irelocationprompt.h"

#include <QPointer>

class QMessageBox;
class QWidget;

/**
 * @brief Production implementation of IRelocationPrompt: a message box that does not block.
 */
class QMessageBoxRelocationPrompt : public IRelocationPrompt
{
public:
    /// @param parent Window the message box belongs to; it also owns the box.
    explicit QMessageBoxRelocationPrompt(QWidget *parent);

    void ask(const QString &deviceName, const QString &newAddress,
             std::function<void(bool accepted)> onAnswer) override;
    void dismiss() override;

private:
    QWidget *parent_ = nullptr;
    QPointer<QMessageBox> box_;
};

#endif  // QMESSAGEBOXRELOCATIONPROMPT_H
