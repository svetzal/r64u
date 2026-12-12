#include "streamadvicecore.h"

#include <QCoreApplication>

namespace streamadvicecore {

namespace {

constexpr auto TranslationContext = "streamadvice";

}  // namespace

QString explainStartFailure(const QString &deviceError)
{
    const auto deviceSays = [&deviceError](const char *text) {
        return deviceError.contains(QLatin1String(text), Qt::CaseInsensitive);
    };

    if (deviceSays("Network Host Resolve Error")) {
        return QCoreApplication::translate(
            TranslationContext,
            "The device could not find this computer from its wired network port. This happens "
            "when its Wi-Fi is on as well. Turn off Wi-Fi on the device and connect r64u to its "
            "wired address.");
    }

    // The first is the wording of newer firmware, the second of older
    if (deviceSays("Wired Ethernet link is down") ||
        deviceSays("No Operational Network Interface")) {
        return QCoreApplication::translate(
            TranslationContext,
            "Streaming needs an Ethernet cable connected to the device. Wi-Fi cannot carry it.");
    }

    return QCoreApplication::translate(TranslationContext, "The stream could not be started: %1")
        .arg(deviceError);
}

QString explainMissingVideo(quint16 videoPort)
{
    return QCoreApplication::translate(
               TranslationContext,
               "The device started the stream, but no video arrived. A firewall on this computer, "
               "or the network between it and the device, may be blocking UDP port %1.")
        .arg(videoPort);
}

}  // namespace streamadvicecore
