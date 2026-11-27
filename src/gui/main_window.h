#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>
#include <QMap>
#include <QString>

class ApiClient;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QSystemTrayIcon;
class QTableWidget;
class QTimer;
class QCloseEvent;
class QEvent;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void buildUi();
    void connectServer();
    void manualConnect();
    bool startLocalDaemon();
    void stopOwnedDaemon();
    void createTrayIcon();
    void showFromTray();
    void hideToTray();
    void quitApp();
    void refreshHealth();
    void refreshTasks();
    void refreshNics();
    void updateTable();
    void updateSelection();
    void updateCards();

    QString selectedTaskId() const;
    QJsonObject selectedTask() const;
    void setStatus(const QString& text, bool error = false);
    void showError(const QString& title, const QString& error);

    void newTask();
    void copyTask();
    void editTask();
    void startTask();
    void stopTask();
    void deleteTask();
    void openLogs();
    void openMonitor();
    void openVlc();

    ApiClient* api_;
    QLineEdit* server_url_;
    QLineEdit* token_;
    QPushButton* connect_button_;
    QLabel* status_label_;
    QLabel* local_ip_label_;
    QLabel* tasks_card_;
    QLabel* running_card_;
    QLabel* bitrate_card_;
    QLabel* auth_card_;
    QTableWidget* table_;

    QPushButton* new_button_;
    QPushButton* copy_button_;
    QPushButton* edit_button_;
    QPushButton* start_button_;
    QPushButton* stop_button_;
    QPushButton* delete_button_;
    QPushButton* logs_button_;
    QPushButton* monitor_button_;
    QPushButton* vlc_button_;
    QPushButton* refresh_button_;

    QJsonArray tasks_;
    QJsonArray nics_;
    QMap<QString, QJsonObject> task_map_;
    QTimer* poll_timer_;
    QSystemTrayIcon* tray_icon_ = nullptr;
    QMenu* tray_menu_ = nullptr;
    qint64 daemon_pid_ = 0;
    int poll_tick_ = 0;
    bool connected_ = false;
    bool auth_hint_shown_ = false;
    bool local_start_attempted_ = false;
    bool quitting_ = false;
    bool tray_hint_shown_ = false;
};
