#include "gui/task_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>

#include "gui/api_client.h"
#include "gui/dialogs.h"

namespace {

void SetLabelVisible(QWidget* root, const QString& text, bool visible) {
    for (QLabel* label : root->findChildren<QLabel*>()) {
        if (label->text().contains(text)) label->setVisible(visible);
    }
}

}  // namespace

TaskDialog::TaskDialog(ApiClient* api, const QJsonArray& nics, QWidget* parent)
    : QDialog(parent), api_(api), nics_(nics) {
    setWindowTitle("新建任务");
    resize(760, 720);

    name_ = new QLineEdit(this);
    source_type_ = new QComboBox(this);
    source_type_->addItem("本地文件", "file");
    source_type_->addItem("网络 URL", "url");
    source_type_->addItem("屏幕捕获（Windows）", "screen");
    source_type_->addItem("采集卡 / 摄像头（DirectShow）", "capture");
    input_ = new QLineEdit(this);
    browse_server_ = new QPushButton("服务器媒体库", this);
    browse_local_ = new QPushButton("本地文件", this);
    probe_ = new QPushButton("探测", this);
    auto* input_row = new QHBoxLayout();
    input_row->addWidget(input_, 1);
    input_row->addWidget(browse_server_);
    input_row->addWidget(browse_local_);
    input_row->addWidget(probe_);

    auto* input_widget = new QWidget(this);
    input_widget->setLayout(input_row);
    input_row->setContentsMargins(0, 0, 0, 0);
    input_widget_ = input_widget;

    loop_ = new QCheckBox("文件循环播放", this);
    loop_->setChecked(true);
    realtime_ = new QCheckBox("按实时速率读取", this);
    realtime_->setChecked(true);
    screen_fps_ = new QSpinBox(this);
    screen_fps_->setRange(1, 120);
    screen_fps_->setValue(30);
    screen_mouse_ = new QCheckBox("捕获鼠标指针", this);
    screen_mouse_->setChecked(true);
    capture_video_ = new QLineEdit(this);
    capture_video_->setPlaceholderText("例如 Webcam C170");
    capture_audio_ = new QLineEdit(this);
    capture_audio_->setPlaceholderText("可留空，例如 麦克风 (Webcam C170)");
    capture_fps_ = new QSpinBox(this);
    capture_fps_->setRange(1, 120);
    capture_fps_->setValue(30);
    capture_width_ = new QSpinBox(this);
    capture_width_->setRange(0, 16384);
    capture_height_ = new QSpinBox(this);
    capture_height_->setRange(0, 16384);
    auto* flags = new QHBoxLayout();
    flags->addWidget(loop_);
    flags->addWidget(realtime_);
    flags->addStretch(1);
    auto* flags_widget = new QWidget(this);
    flags_widget->setLayout(flags);
    flags->setContentsMargins(0, 0, 0, 0);
    flags_widget_ = flags_widget;

    group_ = new QLineEdit("239.1.1.1", this);
    port_ = new QSpinBox(this);
    port_->setRange(1, 65535);
    port_->setValue(5000);
    nic_ = new QComboBox(this);
    populateNics(QString());
    ttl_ = new QSpinBox(this);
    ttl_->setRange(1, 255);
    ttl_->setValue(16);
    dscp_ = new QSpinBox(this);
    dscp_->setRange(0, 63);
    muxrate_ = new QDoubleSpinBox(this);
    muxrate_->setRange(0, 200.0);
    muxrate_->setDecimals(1);
    muxrate_->setSingleStep(0.1);
    muxrate_->setSuffix(" Mbps");
    muxrate_->setSpecialValueText("自动（输入码率×1.15）");
    packet_size_ = new QSpinBox(this);
    packet_size_->setRange(188, 65507);
    packet_size_->setSingleStep(188);
    packet_size_->setValue(1316);
    buffer_kb_ = new QSpinBox(this);
    buffer_kb_->setRange(64, 262144);
    buffer_kb_->setValue(4096);
    speed_ = new QDoubleSpinBox(this);
    speed_->setRange(0.1, 100.0);
    speed_->setDecimals(1);
    speed_->setValue(1.0);
    loopback_ = new QCheckBox("组播回环（同机接收时需要）", this);
    extras_ = new QPlainTextEdit(this);
    extras_->setPlaceholderText("额外目的地，每行 group:port，最多 4 个\n例如 239.1.1.2:5000");
    extras_->setMaximumHeight(64);
    record_ = new QCheckBox("录制 TS 到服务端数据目录", this);
    encode_mode_ = new QComboBox(this);
    encode_mode_->addItem("copy（不转码）", "copy");
    encode_mode_->addItem("H.264 + AAC 转码", "transcode");
    video_encoder_ = new QComboBox(this);
    video_encoder_->addItem("自动（GPU 优先，失败回退 CPU）", "auto");
    video_encoder_->addItem("CPU — libx264", "cpu");
    video_encoder_->addItem("NVIDIA — NVENC", "nvidia");
    video_encoder_->addItem("Intel — QSV", "intel");
    video_encoder_->addItem("AMD — AMF", "amd");
    video_bitrate_ = new QDoubleSpinBox(this);
    video_bitrate_->setRange(0.1, 200.0);
    video_bitrate_->setDecimals(2);
    video_bitrate_->setSingleStep(0.1);
    video_bitrate_->setSuffix(" Mbps");
    video_bitrate_->setValue(4.0);
    audio_bitrate_ = new QDoubleSpinBox(this);
    audio_bitrate_->setRange(0.032, 0.512);
    audio_bitrate_->setDecimals(3);
    audio_bitrate_->setSingleStep(0.001);
    audio_bitrate_->setSuffix(" Mbps");
    audio_bitrate_->setValue(0.128);
    video_width_ = new QSpinBox(this);
    video_width_->setRange(0, 8192);
    video_width_->setSpecialValueText("原始");
    video_height_ = new QSpinBox(this);
    video_height_->setRange(0, 8192);
    video_height_->setSpecialValueText("原始");
    rate_control_ = new QComboBox(this);
    rate_control_->addItem("CBR（固定码率）", "cbr");
    rate_control_->addItem("VBR（质量优先）", "vbr");
    quality_ = new QSpinBox(this);
    quality_->setRange(1, 51);
    quality_->setValue(23);
    preset_ = new QComboBox(this);
    preset_->addItems({"ultrafast", "superfast", "veryfast", "faster", "fast",
                       "medium", "slow", "slower"});
    preset_->setCurrentText("veryfast");
    gop_ = new QSpinBox(this);
    gop_->setRange(0, 600);
    gop_->setValue(0);
    auto_restart_ = new QCheckBox("源断开后自动重连", this);
    auto_restart_->setChecked(true);
    max_retries_ = new QSpinBox(this);
    max_retries_->setRange(0, 1000);
    max_retries_->setValue(10);
    backoff_ = new QSpinBox(this);
    backoff_->setRange(100, 60000);
    backoff_->setSingleStep(100);
    backoff_->setValue(1000);
    backoff_->setSuffix(" ms");

    probe_result_ = new QLabel("尚未探测", this);
    probe_result_->setWordWrap(true);
    probe_result_->setStyleSheet(
        "color:#8d9bb3; font-family: Consolas, monospace; padding:6px; "
        "border:1px dashed #243149; border-radius:6px;");
    muxrate_->setToolTip("CBR 固定码率：持续按设定带宽发送，静态画面也会补包；更稳定但更浪费带宽。使用 VBR 时建议设为 0。");
    video_bitrate_->setToolTip("视频编码目标码率，Mbps；清晰度与带宽的主要权衡。");
    audio_bitrate_->setToolTip("音频编码目标码率，Mbps；128 kbps = 0.128 Mbps。");
    video_encoder_->setToolTip("auto 依次尝试 NVENC → QSV → AMF → CPU，硬件不可用时回退。");
    preset_->setToolTip("编码速度/压缩率权衡：ultrafast 最快，slow 压缩更好但更吃性能。");
    gop_->setToolTip("GOP 关键帧间隔：越短恢复越快、关键帧更占带宽；0 = 自动（约 2 秒）。");
    video_width_->setToolTip("输出宽：0 = 保持原始尺寸；4K 缩到 1280 可显著降码率。");
    video_height_->setToolTip("输出高：与输出宽同时填写。");
    rate_control_->setToolTip("CBR 固定码率更稳定；VBR 质量优先会按画面复杂度分配码率，静态画面更省带宽。");
    quality_->setToolTip("VBR 质量值 1–51：数值越小质量越高、码率越大；屏幕录制建议 20–28。");
    screen_fps_->setToolTip("屏幕捕获帧率：越高鼠标越顺，码率/编码压力越大。");
    capture_fps_->setToolTip("采集卡/摄像头帧率，必须在设备支持范围内。");

    auto* form = new QGridLayout();
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(8);
    int row = 0;
    auto tooltipFor = [](const QString& label) -> QString {
        if (label.contains("CBR")) {
            return "CBR 固定码率：持续按设定带宽发送，静态画面也会补包；更稳定但更浪费带宽。使用 VBR 时建议设为 0。";
        }
        if (label.contains("GOP")) {
            return "GOP 关键帧间隔：越短恢复越快、关键帧更占带宽；0 = 自动（约 2 秒）。";
        }
        if (label.contains("视频码率")) {
            return "视频编码目标/最大码率，Mbps；清晰度与带宽的主要权衡。";
        }
        if (label.contains("音频码率")) {
            return "音频编码目标码率，Mbps；128 kbps = 0.128 Mbps。";
        }
        if (label.contains("视频编码器")) {
            return "auto 依次尝试 NVENC → QSV → AMF → CPU，硬件不可用时回退。";
        }
        if (label.contains("preset")) {
            return "编码速度/压缩率权衡：ultrafast 最快，slow 压缩更好但更吃性能。";
        }
        if (label.contains("质量")) {
            return "VBR 质量值 1–51：数值越小质量越高、码率越大；屏幕录制建议 20–28。";
        }
        if (label.contains("DSCP")) {
            return "DSCP = IP QoS 优先级标记；0 表示普通，交换机/路由器支持时才有效。";
        }
        if (label.contains("TTL")) {
            return "TTL = 组播跳数限制；同一交换机下通常 16 足够。";
        }
        if (label.contains("UDP 包")) {
            return "UDP 包大小必须是 188 的倍数；1316 = 7 个 MPEG-TS 包。";
        }
        if (label.contains("环形缓冲")) {
            return "环形缓冲吸收编码/网络抖动；越大越抗抖，但增加内存和延迟。";
        }
        if (label.contains("屏幕帧率")) {
            return "屏幕捕获帧率：越高鼠标越顺，码率和编码压力越大。";
        }
        if (label.contains("采集帧率")) {
            return "采集卡/摄像头帧率，必须在设备支持范围内。";
        }
        if (label.contains("输出宽") || label.contains("输出高")) {
            return "0 = 保持原始尺寸；缩小输出分辨率可显著降低码率。";
        }
        return {};
    };
    auto addRow = [form, &row, &tooltipFor](int column, const QString& label,
                                            QWidget* widget, int span = 1) {
        auto* caption = new QLabel(label);
        caption->setStyleSheet("color:#8d9bb3;");
        caption->setToolTip(tooltipFor(label));
        form->addWidget(caption, row, column);
        form->addWidget(widget, row, column + 1, 1, span);
        if (column == 2) ++row;
    };
    auto caption = [&tooltipFor](const QString& text) {
        auto* label = new QLabel(text);
        label->setStyleSheet("color:#8d9bb3;");
        label->setToolTip(tooltipFor(text));
        return label;
    };
    auto section = [&](const QString& text) {
        auto* label = new QLabel(text, this);
        label->setStyleSheet(
            "color:#b6c4d8; font-size:13px; font-weight:700; padding-top:8px;");
        form->addWidget(label, row, 0, 1, 4);
        ++row;
    };
    section("输入");
    form->addWidget(new QLabel("任务名称"), row, 0);
    form->addWidget(name_, row, 1, 1, 3);
    ++row;
    form->addWidget(new QLabel("输入类型"), row, 0);
    form->addWidget(source_type_, row, 1, 1, 3);
    ++row;
    form->addWidget(caption("输入（本地路径或网络 URL）"), row, 0);
    form->addWidget(input_widget, row, 1, 1, 3);
    ++row;
    form->addWidget(flags_widget, row, 1, 1, 3);
    ++row;
    form->addWidget(probe_result_, row, 1, 1, 3);
    ++row;
    form->addWidget(caption("屏幕帧率"), row, 0);
    form->addWidget(screen_fps_, row, 1);
    form->addWidget(screen_mouse_, row, 2, 1, 2);
    ++row;
    form->addWidget(caption("采集视频设备"), row, 0);
    form->addWidget(capture_video_, row, 1, 1, 3);
    ++row;
    form->addWidget(caption("采集音频设备"), row, 0);
    form->addWidget(capture_audio_, row, 1, 1, 3);
    ++row;
    addRow(0, "采集帧率", capture_fps_, 1);
    addRow(2, "采集宽（0=自动）", capture_width_, 1);
    addRow(0, "采集高", capture_height_, 1);
    ++row;
    section("输出");
    addRow(0, "组播 / 目的地址", group_, 1);
    addRow(2, "端口", port_, 1);
    addRow(0, "发送网卡", nic_, 1);
    addRow(2, "TTL", ttl_, 1);
    addRow(0, "DSCP", dscp_, 1);
    addRow(2, "CBR 码率 Mbps", muxrate_, 1);
    addRow(0, "UDP 包大小", packet_size_, 1);
    addRow(2, "环形缓冲 KB", buffer_kb_, 1);
    addRow(0, "倍速", speed_, 1);
    addRow(2, "", loopback_, 3);
    ++row;
    form->addWidget(new QLabel("额外目的地"), row, 0);
    form->addWidget(extras_, row, 1, 1, 3);
    ++row;
    form->addWidget(record_, row, 1, 1, 3);
    ++row;
    section("编码");
    form->addWidget(caption("编码模式"), row, 0);
    form->addWidget(encode_mode_, row, 1, 1, 3);
    ++row;
    form->addWidget(caption("视频编码器"), row, 0);
    form->addWidget(video_encoder_, row, 1, 1, 3);
    ++row;
    addRow(0, "视频码率 Mbps", video_bitrate_, 1);
    addRow(2, "音频码率 Mbps", audio_bitrate_, 1);
    addRow(0, "输出宽（0=原始）", video_width_, 1);
    addRow(2, "输出高", video_height_, 1);
    form->addWidget(new QLabel("码率控制"), row, 0);
    form->addWidget(rate_control_, row, 1, 1, 3);
    ++row;
    addRow(0, "VBR 质量值", quality_, 1);
    addRow(0, "x264 preset", preset_, 1);
    addRow(2, "GOP（0=自动）", gop_, 1);
    section("断流重连");
    form->addWidget(auto_restart_, row, 1);
    ++row;
    addRow(0, "最大重试次数", max_retries_, 1);
    addRow(2, "初始退避", backoff_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok,
                                         this);
    buttons->button(QDialogButtonBox::Ok)->setText("保存");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");

    auto* layout = new QVBoxLayout(this);
    auto* form_widget = new QWidget(this);
    form_widget->setLayout(form);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(form_widget);
    layout->addWidget(scroll, 1);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &TaskDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(browse_server_, &QPushButton::clicked, this, &TaskDialog::browseServerMedia);
    connect(browse_local_, &QPushButton::clicked, this, &TaskDialog::browseLocalFile);
    connect(probe_, &QPushButton::clicked, this, &TaskDialog::probeInput);
    connect(source_type_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { syncSourceFields(); });
    connect(encode_mode_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { syncEncodeFields(); });
    connect(rate_control_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { syncEncodeFields(); });
    syncSourceFields();
    syncEncodeFields();
}

void TaskDialog::populateNics(const QString& selected) {
    nic_->clear();
    nic_->addItem("系统默认路由", "");
    for (const auto& value : nics_) {
        const QJsonObject nic = value.toObject();
        const QJsonArray ipv4 = nic.value("ipv4").toArray();
        const QString ip = ipv4.isEmpty() ? QString()
                                          : ipv4.first().toObject().value("addr").toString();
        const QString key = ip.isEmpty() ? nic.value("id").toString() : ip;
        QString label = nic.value("name").toString();
        if (!ip.isEmpty()) label += " — " + ip;
        if (!nic.value("up").toBool()) label += "（未连接）";
        if (nic.value("virtual").toBool()) label += "（虚拟）";
        nic_->addItem(label, key);
    }
    if (!selected.isEmpty()) {
        int index = nic_->findData(selected);
        if (index < 0) {
            nic_->addItem(selected, selected);
            index = nic_->count() - 1;
        }
        nic_->setCurrentIndex(index);
    }
}

void TaskDialog::setTask(const QJsonObject& task) {
    setWindowTitle("编辑任务");
    name_->setText(task.value("name").toString());
    const QJsonObject source = task.value("source").toObject();
    const QString source_type = source.value("type").toString(
        source.value("uri").toString().contains("://") ? "url" : "file");
    int source_index = source_type_->findData(source_type);
    if (source_index < 0) source_index = 0;
    source_type_->setCurrentIndex(source_index);
    input_->setText(source.value("uri").toString());
    loop_->setChecked(source.value("loop").toBool(true));
    const QJsonObject screen = source.value("screen").toObject();
    screen_fps_->setValue(screen.value("fps").toInt(30));
    screen_mouse_->setChecked(screen.value("draw_mouse").toBool(true));
    const QJsonObject capture = source.value("capture").toObject();
    capture_video_->setText(capture.value("video").toString());
    capture_audio_->setText(capture.value("audio").toString());
    capture_fps_->setValue(capture.value("fps").toInt(30));
    capture_width_->setValue(capture.value("width").toInt(0));
    capture_height_->setValue(capture.value("height").toInt(0));
    realtime_->setChecked(task.value("realtime").toBool(true));
    speed_->setValue(task.value("speed").toDouble(1.0));
    const QJsonObject output = task.value("output").toObject();
    group_->setText(output.value("group").toString());
    port_->setValue(output.value("port").toInt(5000));
    ttl_->setValue(output.value("ttl").toInt(16));
    dscp_->setValue(output.value("dscp").toInt(0));
    packet_size_->setValue(output.value("pkt_size").toInt(1316));
    loopback_->setChecked(output.value("loopback").toBool());
    QStringList extra_lines;
    for (const auto& value : output.value("extra").toArray()) {
        const QJsonObject extra = value.toObject();
        extra_lines << QString("%1:%2")
                           .arg(extra.value("group").toString())
                           .arg(extra.value("port").toInt());
    }
    extras_->setPlainText(extra_lines.join('\n'));
    record_->setChecked(task.value("record").toBool());
    const QJsonObject encode = task.value("encode").toObject();
    const int mode_index = encode_mode_->findData(encode.value("mode").toString("copy"));
    if (mode_index >= 0) encode_mode_->setCurrentIndex(mode_index);
    const int encoder_index =
        video_encoder_->findData(encode.value("video_encoder").toString("auto"));
    if (encoder_index >= 0) video_encoder_->setCurrentIndex(encoder_index);
    video_bitrate_->setValue(encode.value("video_bitrate").toInt(4000000) / 1e6);
    audio_bitrate_->setValue(encode.value("audio_bitrate").toInt(128000) / 1e6);
    video_width_->setValue(encode.value("width").toInt(0));
    video_height_->setValue(encode.value("height").toInt(0));
    const int rate_index =
        rate_control_->findData(encode.value("rate_control").toString("cbr"));
    if (rate_index >= 0) rate_control_->setCurrentIndex(rate_index);
    quality_->setValue(encode.value("quality").toInt(23));
    preset_->setCurrentText(encode.value("preset").toString("veryfast"));
    gop_->setValue(encode.value("gop").toInt(0));
    syncSourceFields();
    syncEncodeFields();
    const QString nic = output.value("nic").toString();
    if (!nic.isEmpty()) {
        const int index = nic_->findData(nic);
        if (index >= 0) {
            nic_->setCurrentIndex(index);
        } else {
            nic_->addItem(nic, nic);
            nic_->setCurrentIndex(nic_->count() - 1);
        }
    }
    const QJsonObject mux = task.value("mux").toObject();
    muxrate_->setValue(mux.value("muxrate").toInt(0) / 1e6);
    buffer_kb_->setValue(task.value("buffer_kb").toInt(4096));
    const QJsonObject restart = task.value("restart").toObject();
    auto_restart_->setChecked(restart.value("auto").toBool(true));
    max_retries_->setValue(restart.value("max_retries").toInt(10));
    backoff_->setValue(restart.value("backoff_ms").toInt(1000));
}

void TaskDialog::browseServerMedia() {
    MediaBrowserDialog dialog(api_, this);
    if (dialog.exec() == QDialog::Accepted && !dialog.selectedPath().isEmpty()) {
        input_->setText(dialog.selectedPath());
        if (name_->text().trimmed().isEmpty()) {
            name_->setText(QFileInfo(dialog.selectedPath()).fileName());
        }
    }
}

void TaskDialog::browseLocalFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, "选择媒体文件", QString(),
        "媒体文件 (*.ts *.m2ts *.mts *.trp *.mp4 *.m4v *.mkv *.mov *.flv *.avi *.mp3 *.aac);;所有文件 (*)");
    if (path.isEmpty()) return;
    input_->setText(path);
    if (name_->text().trimmed().isEmpty()) name_->setText(QFileInfo(path).fileName());
}

void TaskDialog::probeInput() {
    const QString input = input_->text().trimmed();
    if (input.isEmpty()) {
        QMessageBox::warning(this, "探测", "请先填写输入路径或 URL。");
        return;
    }
    probe_result_->setText("探测中...");
    QPointer<TaskDialog> guard(this);
    api_->post("/api/v1/probe", {{"input", input}},
               [guard](bool ok, const QJsonObject& data, const QString& error) {
                   if (!guard) return;
                   if (!ok) {
                       guard->probe_result_->setText("探测失败：" + error);
                       return;
                   }
                   const QJsonObject probe = data.value("probe").toObject();
                   QStringList lines;
                   lines << QString("%1 · %2 s · %3 Mbps")
                                .arg(probe.value("format").toString("?"))
                                .arg(probe.value("duration_sec").toDouble(), 0, 'f', 2)
                                .arg(probe.value("bitrate").toDouble() / 1e6, 0, 'f', 3);
                   for (const auto& value : probe.value("streams").toArray()) {
                       const QJsonObject stream = value.toObject();
                       if (stream.value("type").toString() == "video") {
                           lines << QString("#%1 video %2 %3x%4 %5 fps %6 bps")
                                        .arg(stream.value("index").toInt())
                                        .arg(stream.value("codec").toString())
                                        .arg(stream.value("width").toInt())
                                        .arg(stream.value("height").toInt())
                                        .arg(stream.value("fps").toDouble(), 0, 'f', 3)
                                        .arg(stream.value("bitrate").toDouble(), 0, 'f', 0);
                       } else if (stream.value("type").toString() == "audio") {
                           lines << QString("#%1 audio %2 %3 Hz %4 ch %5 bps")
                                        .arg(stream.value("index").toInt())
                                        .arg(stream.value("codec").toString())
                                        .arg(stream.value("sample_rate").toInt())
                                        .arg(stream.value("channels").toInt())
                                        .arg(stream.value("bitrate").toDouble(), 0, 'f', 0);
                       }
                   }
                   guard->probe_result_->setText(lines.join('\n'));
               });
}

void TaskDialog::syncEncodeFields() {
    const bool transcode = encode_mode_->currentData().toString() == "transcode";
    video_encoder_->setEnabled(transcode);
    video_bitrate_->setEnabled(transcode);
    audio_bitrate_->setEnabled(transcode);
    video_width_->setEnabled(transcode);
    video_height_->setEnabled(transcode);
    rate_control_->setEnabled(transcode);
    const bool vbr = rate_control_->currentData().toString() == "vbr";
    quality_->setEnabled(transcode && vbr);
    muxrate_->setEnabled(transcode && !vbr);
    if (vbr) muxrate_->setValue(0);
    preset_->setEnabled(transcode);
    gop_->setEnabled(transcode);

    for (QWidget* widget : {static_cast<QWidget*>(video_encoder_),
                            static_cast<QWidget*>(video_bitrate_),
                            static_cast<QWidget*>(audio_bitrate_),
                            static_cast<QWidget*>(video_width_),
                            static_cast<QWidget*>(video_height_),
                            static_cast<QWidget*>(rate_control_),
                            static_cast<QWidget*>(quality_),
                            static_cast<QWidget*>(preset_),
                            static_cast<QWidget*>(gop_)}) {
        widget->setVisible(transcode);
    }
    SetLabelVisible(this, "视频编码器", transcode);
    SetLabelVisible(this, "视频码率", transcode);
    SetLabelVisible(this, "音频码率", transcode);
    SetLabelVisible(this, "输出宽", transcode);
    SetLabelVisible(this, "输出高", transcode);
    SetLabelVisible(this, "码率控制", transcode);
    SetLabelVisible(this, "质量值", transcode);
    SetLabelVisible(this, "preset", transcode);
    SetLabelVisible(this, "GOP", transcode);
}

void TaskDialog::syncSourceFields() {
    const QString type = source_type_->currentData().toString();
    const bool screen = type == "screen";
    const bool capture = type == "capture";
    const bool media = screen || capture;
    input_->setEnabled(!media);
    browse_server_->setEnabled(!media);
    browse_local_->setEnabled(!media);
    probe_->setEnabled(!media);
    loop_->setEnabled(!media);
    realtime_->setEnabled(!media);
    speed_->setEnabled(!media);
    screen_fps_->setEnabled(screen);
    screen_mouse_->setEnabled(screen);
    capture_video_->setEnabled(capture);
    capture_audio_->setEnabled(capture);
    capture_fps_->setEnabled(capture);
    capture_width_->setEnabled(capture);
    capture_height_->setEnabled(capture);
    encode_mode_->setEnabled(!media);
    input_widget_->setVisible(!media);
    flags_widget_->setVisible(!media);
    probe_result_->setVisible(!media);
    speed_->setVisible(!media);
    SetLabelVisible(this, "输入（本地路径", !media);
    SetLabelVisible(this, "倍速", !media);
    screen_fps_->setVisible(screen);
    screen_mouse_->setVisible(screen);
    SetLabelVisible(this, "屏幕帧率", screen);
    for (QWidget* widget : {static_cast<QWidget*>(capture_video_),
                            static_cast<QWidget*>(capture_audio_),
                            static_cast<QWidget*>(capture_fps_),
                            static_cast<QWidget*>(capture_width_),
                            static_cast<QWidget*>(capture_height_)}) {
        widget->setVisible(capture);
    }
    SetLabelVisible(this, "采集视频设备", capture);
    SetLabelVisible(this, "采集音频设备", capture);
    SetLabelVisible(this, "采集帧率", capture);
    SetLabelVisible(this, "采集宽", capture);
    SetLabelVisible(this, "采集高", capture);
    if (media) {
        loop_->setChecked(false);
        realtime_->setChecked(true);
        speed_->setValue(1.0);
        const int index = encode_mode_->findData("transcode");
        if (index >= 0) encode_mode_->setCurrentIndex(index);
    }
    syncEncodeFields();
}

QJsonArray TaskDialog::extraOutputs() const {
    QJsonArray array;
    for (const QString& line : extras_->toPlainText().split('\n')) {
        const QString text = line.trimmed();
        if (text.isEmpty()) continue;
        const int colon = text.lastIndexOf(':');
        if (colon <= 0) continue;
        bool ok = false;
        const int port = text.mid(colon + 1).trimmed().toInt(&ok);
        const QString group = text.left(colon).trimmed();
        if (!ok || group.isEmpty() || port < 1 || port > 65535) continue;
        array.append(QJsonObject{{"group", group}, {"port", port}});
    }
    return array;
}

QJsonObject TaskDialog::body() const {
    const QJsonArray extra = extraOutputs();
    const QString sourceType = source_type_->currentData().toString();
    const bool screen = sourceType == "screen";
    const bool capture = sourceType == "capture";
    QJsonObject source{
        {"type", sourceType},
        {"uri", screen ? "desktop" : (capture ? "dshow" : input_->text().trimmed())},
        {"loop", (screen || capture) ? false : loop_->isChecked()},
    };
    if (screen) {
        source["screen"] = QJsonObject{
            {"fps", screen_fps_->value()},
            {"x", 0},
            {"y", 0},
            {"width", 0},
            {"height", 0},
            {"draw_mouse", screen_mouse_->isChecked()},
        };
    } else if (capture) {
        source["capture"] = QJsonObject{
            {"video", capture_video_->text().trimmed()},
            {"audio", capture_audio_->text().trimmed()},
            {"fps", capture_fps_->value()},
            {"width", capture_width_->value()},
            {"height", capture_height_->value()},
            {"rtbufsize_mb", 32},
        };
    }
    const QJsonObject output{
        {"group", group_->text().trimmed()},
        {"port", port_->value()},
        {"nic", nic_->currentData().toString()},
        {"ttl", ttl_->value()},
        {"dscp", dscp_->value()},
        {"loopback", loopback_->isChecked()},
        {"pkt_size", packet_size_->value()},
        {"extra", extra},
    };
    const QJsonObject mux{
        {"format", "mpegts"},
        {"muxrate", static_cast<qint64>(muxrate_->value() * 1e6)},
        {"cbr", true},
    };
    const QJsonObject restart{
        {"auto", auto_restart_->isChecked()},
        {"max_retries", max_retries_->value()},
        {"backoff_ms", backoff_->value()},
    };
    const QJsonObject encode{
        {"mode", (screen || capture) ? "transcode" : encode_mode_->currentData().toString()},
        {"video_bitrate", static_cast<qint64>(video_bitrate_->value() * 1e6)},
        {"audio_bitrate", static_cast<qint64>(audio_bitrate_->value() * 1e6)},
        {"width", video_width_->value()},
        {"height", video_height_->value()},
        {"rate_control", rate_control_->currentData().toString()},
        {"quality", quality_->value()},
        {"preset", preset_->currentText()},
        {"gop", gop_->value()},
        {"video_encoder", video_encoder_->currentData().toString()},
    };
    return {
        {"name", name_->text().trimmed()},
        {"source", source},
        {"output", output},
        {"mux", mux},
        {"encode", encode},
        {"restart", restart},
        {"realtime", realtime_->isChecked()},
        {"speed", speed_->value()},
        {"buffer_kb", buffer_kb_->value()},
        {"record", record_->isChecked()},
    };
}

void TaskDialog::accept() {
    const QString sourceType = source_type_->currentData().toString();
    const bool screen = sourceType == "screen";
    const bool capture = sourceType == "capture";
    if (!screen && !capture && input_->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "任务", "请填写输入路径或 URL。");
        return;
    }
    if (capture && capture_video_->text().trimmed().isEmpty() &&
        capture_audio_->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "任务", "请填写采集视频或音频设备。");
        return;
    }
    if (group_->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "任务", "请填写组播或目的地址。");
        return;
    }
    if (packet_size_->value() % 188 != 0) {
        QMessageBox::warning(this, "任务", "UDP 包大小必须是 188 的倍数。");
        return;
    }
    int nonempty_lines = 0;
    for (const QString& line : extras_->toPlainText().split('\n')) {
        if (!line.trimmed().isEmpty()) ++nonempty_lines;
    }
    const QJsonArray extra = extraOutputs();
    if (extra.size() != nonempty_lines) {
        QMessageBox::warning(this, "任务", "额外目的地格式必须是 group:port，每行一个。");
        return;
    }
    if (extra.size() > 4) {
        QMessageBox::warning(this, "任务", "最多 4 个额外目的地。");
        return;
    }
    QDialog::accept();
}
