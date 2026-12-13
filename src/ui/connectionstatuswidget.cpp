#include "connectionstatuswidget.h"

#include "core/themecore.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QStyle>

#include <algorithm>

namespace {

constexpr int kLedSize = 10;  // visual.md 6.6

/// A label that asks for room for its whole text but makes do with less, leaving out the
/// middle. In the toolbar it gives way before a button lands in the overflow menu.
class ShrinkingLabel : public QLabel
{
public:
    using QLabel::QLabel;

    [[nodiscard]] QSize minimumSizeHint() const override
    {
        constexpr int readableChars = 8;
        QSize size = QLabel::minimumSizeHint();
        size.setWidth(std::min(size.width(), fontMetrics().averageCharWidth() * readableChars));
        return size;
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (width() >= sizeHint().width()) {
            QLabel::paintEvent(event);
            return;
        }
        QPainter painter(this);
        const QRect area = contentsRect();
        style()->drawItemText(&painter, area, static_cast<int>(alignment()), palette(), isEnabled(),
                              fontMetrics().elidedText(text(), Qt::ElideMiddle, area.width()),
                              foregroundRole());
    }
};

}  // namespace

ConnectionStatusWidget::ConnectionStatusWidget(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(8);

    indicator_ = new QLabel();
    indicator_->setFixedSize(kLedSize, kLedSize);
    layout->addWidget(indicator_);

    statusLabel_ = new QLabel(tr("Disconnected"));
    layout->addWidget(statusLabel_);

    hostnameLabel_ = new ShrinkingLabel();
    hostnameLabel_->setVisible(false);
    layout->addWidget(hostnameLabel_);

    firmwareLabel_ = new QLabel();
    firmwareLabel_->setVisible(false);
    layout->addWidget(firmwareLabel_);

    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            [this](Qt::ColorScheme) { updateDisplay(); });

    updateDisplay();
}

void ConnectionStatusWidget::setConnected(bool connected)
{
    connected_ = connected;
    connecting_ = false;
    if (!connected_) {
        hostnameLabel_->clear();
        hostnameLabel_->setVisible(false);
        firmwareLabel_->clear();
        firmwareLabel_->setVisible(false);
    }
    updateDisplay();
}

void ConnectionStatusWidget::setConnecting(bool connecting)
{
    connecting_ = connecting;
    if (connecting_) {
        connected_ = false;
        hostnameLabel_->clear();
        hostnameLabel_->setVisible(false);
        firmwareLabel_->clear();
        firmwareLabel_->setVisible(false);
    }
    updateDisplay();
}

void ConnectionStatusWidget::setHostname(const QString &hostname)
{
    hostnameLabel_->setText(hostname);
    hostnameLabel_->setToolTip(hostname);  // the label may show it shortened
    hostnameLabel_->setVisible(!hostname.isEmpty() && connected_);
}

void ConnectionStatusWidget::setFirmwareVersion(const QString &version)
{
    firmwareLabel_->setText(QString("(%1)").arg(version));
    firmwareLabel_->setVisible(!version.isEmpty() && connected_);
}

void ConnectionStatusWidget::updateDisplay()
{
    const themecore::Tokens tokens = themecore::currentTokens();

    QColor led = tokens.ledOff;
    QString status = tr("Disconnected");
    if (connecting_) {
        led = tokens.stateWarning;
        status = tr("Connecting…");
    } else if (connected_) {
        led = tokens.stateConnected;
        status = tr("Connected");
    }

    statusLabel_->setText(status);
    indicator_->setStyleSheet(QStringLiteral("background-color: %1; border-radius: %2px;")
                                  .arg(led.name())
                                  .arg(kLedSize / 2));
    firmwareLabel_->setStyleSheet(QStringLiteral("color: %1;").arg(tokens.textMuted.name()));
}
