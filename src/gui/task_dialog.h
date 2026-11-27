#pragma once

#include <QDialog>
#include <QJsonArray>
#include <QJsonObject>

class ApiClient;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

class TaskDialog : public QDialog {
    Q_OBJECT

public:
    TaskDialog(ApiClient* api, const QJsonArray& nics, QWidget* parent = nullptr);

    void setTask(const QJsonObject& task);
    QJsonObject body() const;

protected:
    void accept() override;

private:
    void populateNics(const QString& selected);
    void browseServerMedia();
    void browseLocalFile();
    void probeInput();
    QJsonArray extraOutputs() const;
    void syncEncodeFields();
    void syncSourceFields();

    ApiClient* api_;
    QJsonArray nics_;
    QLineEdit* name_;
    QComboBox* source_type_;
    QLineEdit* input_;
    QWidget* input_widget_;
    QWidget* flags_widget_;
    QPushButton* browse_server_;
    QPushButton* browse_local_;
    QPushButton* probe_;
    QCheckBox* loop_;
    QCheckBox* realtime_;
    QSpinBox* screen_fps_;
    QCheckBox* screen_mouse_;
    QLineEdit* capture_video_;
    QLineEdit* capture_audio_;
    QSpinBox* capture_fps_;
    QSpinBox* capture_width_;
    QSpinBox* capture_height_;
    QLineEdit* group_;
    QSpinBox* port_;
    QComboBox* nic_;
    QSpinBox* ttl_;
    QSpinBox* dscp_;
    QDoubleSpinBox* muxrate_;
    QSpinBox* packet_size_;
    QSpinBox* buffer_kb_;
    QDoubleSpinBox* speed_;
    QCheckBox* loopback_;
    QPlainTextEdit* extras_;
    QCheckBox* record_;
    QComboBox* encode_mode_;
    QComboBox* video_encoder_;
    QDoubleSpinBox* video_bitrate_;
    QDoubleSpinBox* audio_bitrate_;
    QSpinBox* video_width_;
    QSpinBox* video_height_;
    QComboBox* rate_control_;
    QSpinBox* quality_;
    QComboBox* preset_;
    QSpinBox* gop_;
    QCheckBox* auto_restart_;
    QSpinBox* max_retries_;
    QSpinBox* backoff_;
    QLabel* probe_result_;
};
