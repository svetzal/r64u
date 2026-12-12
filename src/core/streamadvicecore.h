#ifndef STREAMADVICECORE_H
#define STREAMADVICECORE_H

#include <QString>

/**
 * @brief Pure functions that word what went wrong with a stream, and what to do about it.
 */
namespace streamadvicecore {

/**
 * @brief Explains why the device did not start a stream.
 *
 * Known device errors become advice; anything else is passed on in the device's own words.
 *
 * @param deviceError Error text from the stream start request.
 * @return User-facing explanation.
 */
[[nodiscard]] QString explainStartFailure(const QString &deviceError);

/**
 * @brief Explains a stream the device started but that never reached this computer.
 *
 * An accepted start means the device had a wired link and found this computer, so
 * whatever is wrong lies between the two.
 *
 * @param videoPort UDP port the video was expected on.
 * @return User-facing explanation.
 */
[[nodiscard]] QString explainMissingVideo(quint16 videoPort);

}  // namespace streamadvicecore

#endif  // STREAMADVICECORE_H
