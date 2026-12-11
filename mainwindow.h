#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTableWidget>
#include <QLineEdit>
#include <QProgressBar>
#include <QLabel>
#include <QTimer>
#include <QSet>
#include <QMap>
#include <vector>

struct ProcessInfo {
    unsigned long pid;
    QString name;
    QString state;
    double cpuPercent;
    double memoryMB;
};

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void refreshProcesses();
    void onSearchTextChanged(const QString &text);
    void onTerminateProcess();
    void onSuspendProcess();
    void onResumeProcess();

private:
    void setupUI();
    void updateTableDisplay();
    unsigned long getSelectedPid();
    std::vector<ProcessInfo> fetchSystemProcesses();
    double fetchTotalMemoryUsage(double &usedGB, double &totalGB);
    double fetchTotalCpuUsage();

    std::vector<ProcessInfo> m_allProcesses;
    QSet<unsigned long> m_suspendedPids;
    QMap<unsigned long, unsigned long long> m_prevProcTime;
    unsigned long long m_prevSysTime;
    unsigned long long m_prevIdleTime;

    QLineEdit *txtSearch;
    QProgressBar *barCpu;
    QProgressBar *barRam;
    QLabel *lblStats;
    QTableWidget *tblProcesses;
    QTimer *refreshTimer;
};

#endif // MAINWINDOW_H
