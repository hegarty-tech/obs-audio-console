#pragma once

#include <QObject>
#include <QStringList>

/* Input names for any connected device, plus hot-plug events. OBS itself only
 * names the inputs of the device a source is already using. */
class ConsoleAudioDevices : public QObject {
	Q_OBJECT

public:
	static ConsoleAudioDevices *instance();
	~ConsoleAudioDevices() override;

	/* One entry per device input; empty if the device is not connected. */
	QStringList inputNames(const QString &uid) const;

signals:
	void devicesChanged(); // always emitted on the UI thread

private:
	explicit ConsoleAudioDevices(QObject *parent);
};
