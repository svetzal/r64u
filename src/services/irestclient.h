#ifndef IRESTCLIENT_H
#define IRESTCLIENT_H

#include "devicetypes.h"
#include "ierroremitter.h"

#include "core/c64inputcore.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

/**
 * @brief Abstract interface for REST client implementations.
 *
 * This interface defines the contract for communicating with Ultimate 64/II+
 * devices via the REST API. It enables dependency injection for testing by
 * allowing mock implementations to be swapped in at runtime.
 *
 * @par Example usage:
 * @code
 * // Production code
 * IRestClient *rest = new C64URestClient(this);
 *
 * // Test code
 * IRestClient *rest = new MockRestClient(this);
 *
 * // Both can be used identically
 * rest->setHost("192.168.1.64");
 * rest->getInfo();
 * @endcode
 */
class IRestClient : public IErrorEmitter
{
    Q_OBJECT

public:
    explicit IRestClient(QObject *parent = nullptr);
    ~IRestClient() override = default;

    virtual void setHost(const QString &host) = 0;
    [[nodiscard]] virtual QString host() const = 0;
    virtual void setPassword(const QString &password) = 0;
    [[nodiscard]] virtual bool hasPassword() const = 0;

    virtual void getVersion() = 0;
    virtual void getInfo() = 0;

    /**
     * @brief Plays a SID music file.
     * @param filePath Path to the SID file on the device.
     * @param songNumber Song index for multi-song SIDs; -1 selects the default song.
     */
    virtual void playSid(const QString &filePath, int songNumber = -1) = 0;

    virtual void playMod(const QString &filePath) = 0;
    virtual void loadPrg(const QString &filePath) = 0;
    virtual void runPrg(const QString &filePath) = 0;
    virtual void runCrt(const QString &filePath) = 0;

    virtual void getDrives() = 0;

    /**
     * @brief Looks quietly whether the drives have changed, for checks the user did not ask for.
     *
     * Answered by drivesChecked() or, when it fails, not at all: no other signal is emitted.
     * Does nothing while an earlier check is unanswered. A check still unanswered when the
     * drives are asked for with getDrives(), a disk is mounted or ejected, or the host is set
     * is dropped, because its answer may be out of date.
     */
    virtual void checkDrives() = 0;

    /**
     * @brief Mounts a disk image on a drive.
     * @param drive Drive identifier (e.g., "A").
     * @param imagePath Path to the disk image.
     * @param mode Mount mode: "readonly" or "readwrite".
     */
    virtual void mountImage(const QString &drive, const QString &imagePath,
                            const QString &mode = "readwrite") = 0;

    virtual void unmountImage(const QString &drive) = 0;
    virtual void resetDrive(const QString &drive) = 0;

    virtual void resetMachine() = 0;
    virtual void rebootMachine() = 0;
    virtual void pauseMachine() = 0;
    virtual void resumeMachine() = 0;
    virtual void powerOffMachine() = 0;
    virtual void pressMenuButton() = 0;

    /**
     * @brief Writes data to C64 memory via DMA.
     * @param address Hexadecimal memory address (e.g., "0277").
     * @param data Data bytes to write.
     */
    virtual void writeMem(const QString &address, const QByteArray &data) = 0;

    /**
     * @brief Types text into the C64 via keyboard buffer injection.
     * @param text Text to type (ASCII, converted to PETSCII).
     */
    virtual void typeText(const QString &text) = 0;

    /**
     * @brief Presses and releases keys on the C64's keyboard.
     *
     * Answered by inputEventsSent(), inputEventsFailed() or inputEventsUnsupported(), never by
     * the operation signals or connectionError(). Requests may overtake each other, so wait for
     * the answer before sending more. Events that only release keys go to the device the last
     * keys were pressed on, even if setHost() has named another since.
     * @param events What to do, in order; at most c64inputcore::MaxBatchSize.
     */
    virtual void sendInputEvents(const QList<c64inputcore::InputEvent> &events) = 0;

    /**
     * @brief Asks the device to start sending a stream.
     *
     * Answered by streamStarted() or streamStartFailed(), never by the operation
     * signals or connectionError().
     * @param stream The stream to start.
     * @param target Where to send it, as "IP:port".
     */
    virtual void startStream(DeviceStream stream, const QString &target) = 0;

    /**
     * @brief Asks the device that last started a stream to stop one.
     *
     * Goes to that device even if setHost() has named another since. Answered by
     * streamStopped() or streamStopFailed() only.
     * @param stream The stream to stop.
     */
    virtual void stopStream(DeviceStream stream) = 0;

    virtual void getFileInfo(const QString &path) = 0;

    /**
     * @brief Creates a new D64 disk image.
     * @param path Path where the image will be created.
     * @param diskName Optional disk name.
     * @param tracks Number of tracks: 35 or 40.
     */
    virtual void createD64(const QString &path, const QString &diskName = QString(),
                           int tracks = 35) = 0;

    virtual void createD81(const QString &path, const QString &diskName = QString()) = 0;

    virtual void getConfigCategories() = 0;

    /**
     * @brief Gets all items in a configuration category.
     * @param category Category name.
     */
    virtual void getConfigCategoryItems(const QString &category) = 0;

    /**
     * @brief Gets a single configuration item value.
     * @param category Category name.
     * @param item Item name within the category.
     */
    virtual void getConfigItem(const QString &category, const QString &item) = 0;

    /**
     * @brief Sets a single configuration item value.
     * @param category Configuration category name.
     * @param item Configuration item name.
     * @param value New value for the item.
     */
    virtual void setConfigItem(const QString &category, const QString &item,
                               const QVariant &value) = 0;

    /**
     * @brief Updates multiple configuration values in one call.
     * @param configs JSON object mapping configuration keys to values.
     */
    virtual void updateConfigsBatch(const QJsonObject &configs) = 0;

    virtual void saveConfigToFlash() = 0;
    virtual void loadConfigFromFlash() = 0;
    virtual void resetConfigToDefaults() = 0;

signals:
    void versionReceived(const QString &version);
    void infoReceived(const DeviceInfo &info);
    void drivesReceived(const QList<DriveInfo> &drives);

    /// Emitted when a checkDrives() succeeded, whether or not anything changed.
    void drivesChecked(const QList<DriveInfo> &drives);

    void fileInfoReceived(const QString &path, qint64 size, const QString &extension);
    void configCategoriesReceived(const QStringList &categories);

    /**
     * @brief Emitted when configuration category items are received.
     * @param category Category name.
     * @param items Map of item names to metadata including current values and options.
     */
    void configCategoryItemsReceived(const QString &category,
                                     const QHash<QString, ConfigItemMetadata> &items);

    void configItemReceived(const QString &category, const QString &item, const QVariant &value);
    void configItemSet(const QString &category, const QString &item);
    void configsUpdated();
    void configSavedToFlash();
    void configLoadedFromFlash();
    void configResetToDefaults();

    void streamStarted(DeviceStream stream);

    /**
     * @brief Emitted when a stream did not start.
     *
     * Not forwarded to errorReported(): the requester decides what the user hears,
     * because both streams of a session usually fail together.
     * @param stream The stream that did not start.
     * @param error The device's own error text, or the network error.
     */
    void streamStartFailed(DeviceStream stream, const QString &error);

    void streamStopped(DeviceStream stream);

    /// Emitted when a stream stop went unconfirmed. Not forwarded to errorReported().
    void streamStopFailed(DeviceStream stream, const QString &error);

    /// Emitted when the device has carried out the events of sendInputEvents().
    void inputEventsSent();

    /**
     * @brief Emitted when it is unknown whether the device carried out the events.
     *
     * Not forwarded to errorReported(): the requester decides what the user hears.
     * @param error The device's own error text, or the network error.
     */
    void inputEventsFailed(const QString &error);

    /// Emitted when the device cannot take input events at all: its firmware is too old, or
    /// it is a cartridge.
    void inputEventsUnsupported();

    void operationSucceeded(const QString &operation);
    void operationFailed(const QString &operation, const QString &error);
    /// The device could not be reached. Not forwarded to errorReported():
    /// DeviceConnectionManager reports it, as it knows what the failure means.
    void connectionError(const QString &error);
};

#endif  // IRESTCLIENT_H
