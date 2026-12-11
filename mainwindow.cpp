#include "mainwindow.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QHeaderView>
#include <QMessageBox>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
typedef LONG (NTAPI *NtSuspendProcess)(HANDLE ProcessHandle);
typedef LONG (NTAPI *NtResumeProcess)(HANDLE ProcessHandle);
#else
#include <dirent.h>
#include <signal.h>
#include <unistd.h>
#include <fstream>
#include <sstream>
#include <cctype>
#endif

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), m_prevSysTime(0), m_prevIdleTime(0) {
    setupUI();
    refreshProcesses();

    refreshTimer = new QTimer(this);
    connect(refreshTimer, &QTimer::timeout, this, &MainWindow::refreshProcesses);
    refreshTimer->start(2000);
}

MainWindow::~MainWindow() {}

void MainWindow::setupUI() {
    setWindowTitle("Simple Task Manager — Operating Systems Project (ECU)");
    resize(1020, 680);

    setStyleSheet(R"(
        QMainWindow { background-color: #F1F5F9; }
        QGroupBox {
            font-weight: bold; font-size: 13px; color: #1B365D;
            border: 1px solid #CBD5E1; border-radius: 6px;
            margin-top: 10px; background-color: #FFFFFF; padding-top: 12px;
        }
        QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; }
        QPushButton {
            background-color: #1B365D; color: white; font-weight: bold;
            border-radius: 4px; padding: 7px 14px; font-size: 12px;
        }
        QPushButton:hover { background-color: #274C7E; }
        QPushButton#btnTerm { background-color: #B91C1C; }
        QPushButton#btnTerm:hover { background-color: #991B1B; }
        QPushButton#btnSusp { background-color: #B45309; }
        QPushButton#btnSusp:hover { background-color: #92400E; }
        QPushButton#btnRes { background-color: #0F766E; }
        QPushButton#btnRes:hover { background-color: #115E59; }
        QTableWidget {
            border: 1px solid #CBD5E1; gridline-color: #E2E8F0;
            font-size: 12px; selection-background-color: #DBEAFE; selection-color: #0F172A;
        }
        QHeaderView::section {
            background-color: #1B365D; color: white;
            font-weight: bold; padding: 6px; border: 1px solid #1B365D;
        }
        QProgressBar {
            border: 1px solid #CBD5E1; border-radius: 4px;
            text-align: center; font-weight: bold; height: 20px; background: #E2E8F0;
        }
        QProgressBar::chunk { background-color: #0F766E; border-radius: 3px; }
    )");

    QWidget *central = new QWidget(this);
    setCentralWidget(central);
    QVBoxLayout *mainLayout = new QVBoxLayout(central);
    mainLayout->setSpacing(10);
    mainLayout->setContentsMargins(14, 14, 14, 14);

    QLabel *header = new QLabel("Simple Task Manager — Live OS Process & Resource Monitor");
    header->setStyleSheet("font-size: 18px; font-weight: bold; color: #1B365D;");
    mainLayout->addWidget(header);

    QGroupBox *grpRes = new QGroupBox("System Resource Usage (Live)");
    QHBoxLayout *resLayout = new QHBoxLayout(grpRes);

    barCpu = new QProgressBar();
    barCpu->setRange(0, 100);
    barRam = new QProgressBar();
    barRam->setRange(0, 100);
    lblStats = new QLabel("Processes: 0");
    lblStats->setStyleSheet("font-weight: bold; color: #1B365D; padding-left: 8px;");

    resLayout->addWidget(new QLabel("CPU Load:"));
    resLayout->addWidget(barCpu, 1);
    resLayout->addWidget(new QLabel("RAM Usage:"));
    resLayout->addWidget(barRam, 1);
    resLayout->addWidget(lblStats);
    mainLayout->addWidget(grpRes);

    QGroupBox *grpCtrl = new QGroupBox("Process Search & Lifecycle Control (Ch3 & Ch6)");
    QHBoxLayout *ctrlLayout = new QHBoxLayout(grpCtrl);

    txtSearch = new QLineEdit();
    txtSearch->setPlaceholderText("Search by Process Name or PID (e.g. notepad, chrome, 1234)...");
    txtSearch->setStyleSheet("padding: 6px; border: 1px solid #CBD5E1; border-radius: 4px; font-size: 12px;");

    QPushButton *btnRefresh = new QPushButton("Refresh Now");
    QPushButton *btnSusp = new QPushButton("Suspend (Pause)");
    btnSusp->setObjectName("btnSusp");
    QPushButton *btnRes = new QPushButton("Resume");
    btnRes->setObjectName("btnRes");
    QPushButton *btnTerm = new QPushButton("Terminate (End Task)");
    btnTerm->setObjectName("btnTerm");

    ctrlLayout->addWidget(txtSearch, 1);
    ctrlLayout->addWidget(btnRefresh);
    ctrlLayout->addWidget(btnSusp);
    ctrlLayout->addWidget(btnRes);
    ctrlLayout->addWidget(btnTerm);
    mainLayout->addWidget(grpCtrl);

    tblProcesses = new QTableWidget(0, 5);
    tblProcesses->setHorizontalHeaderLabels({"PID", "Process Name", "State", "CPU (%)", "Memory (MB)"});
    tblProcesses->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tblProcesses->setSelectionBehavior(QAbstractItemView::SelectRows);
    tblProcesses->setSelectionMode(QAbstractItemView::SingleSelection);
    tblProcesses->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mainLayout->addWidget(tblProcesses, 1);

    connect(txtSearch, &QLineEdit::textChanged, this, &MainWindow::onSearchTextChanged);
    connect(btnRefresh, &QPushButton::clicked, this, &MainWindow::refreshProcesses);
    connect(btnSusp, &QPushButton::clicked, this, &MainWindow::onSuspendProcess);
    connect(btnRes, &QPushButton::clicked, this, &MainWindow::onResumeProcess);
    connect(btnTerm, &QPushButton::clicked, this, &MainWindow::onTerminateProcess);
}

void MainWindow::refreshProcesses() {
    double usedGB = 0, totalGB = 0;
    double ramPct = fetchTotalMemoryUsage(usedGB, totalGB);
    double cpuPct = fetchTotalCpuUsage();

    barCpu->setValue(static_cast<int>(cpuPct));
    barCpu->setFormat(QString::number(cpuPct, 'f', 1) + "%");

    barRam->setValue(static_cast<int>(ramPct));
    barRam->setFormat(QString("%1% (%2 / %3 GB)")
                      .arg(QString::number(ramPct, 'f', 1))
                      .arg(QString::number(usedGB, 'f', 1))
                      .arg(QString::number(totalGB, 'f', 1)));

    m_allProcesses = fetchSystemProcesses();
    lblStats->setText(QString("Active Processes: %1").arg(m_allProcesses.size()));
    updateTableDisplay();
}

void MainWindow::onSearchTextChanged(const QString &) {
    updateTableDisplay();
}

void MainWindow::updateTableDisplay() {
    unsigned long selectedPid = getSelectedPid();
    QString filter = txtSearch->text().trimmed().toLower();

    std::vector<ProcessInfo> filtered;
    for (const auto &p : m_allProcesses) {
        if (filter.isEmpty() ||
            p.name.toLower().contains(filter) ||
            QString::number(p.pid).contains(filter)) {
            filtered.push_back(p);
        }
    }

    tblProcesses->setRowCount(static_cast<int>(filtered.size()));
    int rowToSelect = -1;

    for (int i = 0; i < static_cast<int>(filtered.size()); ++i) {
        const auto &p = filtered[i];
        if (p.pid == selectedPid) rowToSelect = i;

        tblProcesses->setItem(i, 0, new QTableWidgetItem(QString::number(p.pid)));
        tblProcesses->setItem(i, 1, new QTableWidgetItem(p.name));

        QTableWidgetItem *stateItem = new QTableWidgetItem(p.state);
        if (p.state == "Suspended") {
            stateItem->setForeground(QColor("#B45309"));
            QFont f = stateItem->font(); f.setBold(true); stateItem->setFont(f);
        } else {
            stateItem->setForeground(QColor("#0F766E"));
        }
        tblProcesses->setItem(i, 2, stateItem);

        tblProcesses->setItem(i, 3, new QTableWidgetItem(QString::number(p.cpuPercent, 'f', 1) + "%"));
        tblProcesses->setItem(i, 4, new QTableWidgetItem(QString::number(p.memoryMB, 'f', 2) + " MB"));
    }

    if (rowToSelect != -1) {
        tblProcesses->selectRow(rowToSelect);
    }
}

unsigned long MainWindow::getSelectedPid() {
    int row = tblProcesses->currentRow();
    if (row < 0) return 0;
    QTableWidgetItem *item = tblProcesses->item(row, 0);
    return item ? item->text().toULong() : 0;
}

void MainWindow::onTerminateProcess() {
    unsigned long pid = getSelectedPid();
    if (pid == 0) {
        QMessageBox::warning(this, "No Selection", "Please select a process from the table first.");
        return;
    }

    auto reply = QMessageBox::question(this, "Confirm Terminate",
                                       QString("Are you sure you want to terminate PID %1?").arg(pid));
    if (reply != QMessageBox::Yes) return;

#ifdef _WIN32
    HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (hProcess && TerminateProcess(hProcess, 1)) {
        CloseHandle(hProcess);
        m_suspendedPids.remove(pid);
        QMessageBox::information(this, "Success", QString("Process PID %1 terminated.").arg(pid));
        refreshProcesses();
    } else {
        if (hProcess) CloseHandle(hProcess);
        QMessageBox::critical(this, "Access Denied", "Cannot terminate system/protected process.");
    }
#else
    if (kill(static_cast<pid_t>(pid), SIGKILL) == 0) {
        m_suspendedPids.remove(pid);
        QMessageBox::information(this, "Success", QString("Process PID %1 terminated (SIGKILL).").arg(pid));
        refreshProcesses();
    } else {
        QMessageBox::critical(this, "Access Denied", "Permission denied (EPERM).");
    }
#endif
}

void MainWindow::onSuspendProcess() {
    unsigned long pid = getSelectedPid();
    if (pid == 0) {
        QMessageBox::warning(this, "No Selection", "Please select a process to suspend.");
        return;
    }

#ifdef _WIN32
    HANDLE hProcess = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pid);
    HMODULE hNtDll = GetModuleHandleA("ntdll.dll");
    if (hProcess && hNtDll) {
        NtSuspendProcess pfnSuspend = (NtSuspendProcess)GetProcAddress(hNtDll, "NtSuspendProcess");
        if (pfnSuspend && pfnSuspend(hProcess) == 0) {
            m_suspendedPids.insert(pid);
            CloseHandle(hProcess);
            QMessageBox::information(this, "Suspended", QString("Process PID %1 is now Suspended.").arg(pid));
            refreshProcesses();
            return;
        }
    }
    if (hProcess) CloseHandle(hProcess);
    QMessageBox::critical(this, "Error", "Failed to suspend process (Access Denied).");
#else
    if (kill(static_cast<pid_t>(pid), SIGSTOP) == 0) {
        m_suspendedPids.insert(pid);
        QMessageBox::information(this, "Suspended", QString("Process PID %1 suspended (SIGSTOP).").arg(pid));
        refreshProcesses();
    } else {
        QMessageBox::critical(this, "Error", "Failed to suspend process (EPERM).");
    }
#endif
}

void MainWindow::onResumeProcess() {
    unsigned long pid = getSelectedPid();
    if (pid == 0) {
        QMessageBox::warning(this, "No Selection", "Please select a process to resume.");
        return;
    }

#ifdef _WIN32
    HANDLE hProcess = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pid);
    HMODULE hNtDll = GetModuleHandleA("ntdll.dll");
    if (hProcess && hNtDll) {
        NtResumeProcess pfnResume = (NtResumeProcess)GetProcAddress(hNtDll, "NtResumeProcess");
        if (pfnResume && pfnResume(hProcess) == 0) {
            m_suspendedPids.remove(pid);
            CloseHandle(hProcess);
            QMessageBox::information(this, "Resumed", QString("Process PID %1 resumed execution.").arg(pid));
            refreshProcesses();
            return;
        }
    }
    if (hProcess) CloseHandle(hProcess);
    QMessageBox::critical(this, "Error", "Failed to resume process.");
#else
    if (kill(static_cast<pid_t>(pid), SIGCONT) == 0) {
        m_suspendedPids.remove(pid);
        QMessageBox::information(this, "Resumed", QString("Process PID %1 resumed (SIGCONT).").arg(pid));
        refreshProcesses();
    } else {
        QMessageBox::critical(this, "Error", "Failed to resume process.");
    }
#endif
}

double MainWindow::fetchTotalMemoryUsage(double &usedGB, double &totalGB) {
#ifdef _WIN32
    MEMORYSTATUSEX memInfo;
    memInfo.dwLength = sizeof(MEMORYSTATUSEX);
    if (GlobalMemoryStatusEx(&memInfo)) {
        totalGB = memInfo.ullTotalPhys / (1024.0 * 1024.0 * 1024.0);
        double availGB = memInfo.ullAvailPhys / (1024.0 * 1024.0 * 1024.0);
        usedGB = totalGB - availGB;
        return static_cast<double>(memInfo.dwMemoryLoad);
    }
    return 0.0;
#else
    std::ifstream file("/proc/meminfo");
    std::string key;
    unsigned long value = 0, memTotal = 0, memAvail = 0;
    std::string unit;
    while (file >> key >> value >> unit) {
        if (key == "MemTotal:") memTotal = value;
        else if (key == "MemAvailable:") memAvail = value;
    }
    if (memTotal > 0) {
        totalGB = memTotal / (1024.0 * 1024.0);
        usedGB = (memTotal - memAvail) / (1024.0 * 1024.0);
        return (usedGB / totalGB) * 100.0;
    }
    return 0.0;
#endif
}

double MainWindow::fetchTotalCpuUsage() {
#ifdef _WIN32
    FILETIME idleTime, kernelTime, userTime;
    if (!GetSystemTimes(&idleTime, &kernelTime, &userTime)) return 0.0;

    auto toULL = [](const FILETIME &ft) -> unsigned long long {
        return (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    };

    unsigned long long idle = toULL(idleTime);
    unsigned long long sys = toULL(kernelTime) + toULL(userTime);

    double cpu = 0.0;
    if (m_prevSysTime > 0 && sys > m_prevSysTime) {
        unsigned long long sysDiff = sys - m_prevSysTime;
        unsigned long long idleDiff = idle - m_prevIdleTime;
        cpu = (1.0 - (static_cast<double>(idleDiff) / sysDiff)) * 100.0;
    }
    m_prevSysTime = sys;
    m_prevIdleTime = idle;
    return std::max(0.0, std::min(100.0, cpu));
#else
    std::ifstream file("/proc/stat");
    std::string cpuLabel;
    unsigned long long user, nice, system, idle, iowait, irq, softirq;
    if (file >> cpuLabel >> user >> nice >> system >> idle >> iowait >> irq >> softirq) {
        unsigned long long idleAll = idle + iowait;
        unsigned long long total = user + nice + system + idleAll + irq + softirq;
        double pct = 0.0;
        if (m_prevSysTime > 0 && total > m_prevSysTime) {
            unsigned long long dTotal = total - m_prevSysTime;
            unsigned long long dIdle = idleAll - m_prevIdleTime;
            pct = ((double)(dTotal - dIdle) / dTotal) * 100.0;
        }
        m_prevSysTime = total;
        m_prevIdleTime = idleAll;
        return std::max(0.0, std::min(100.0, pct));
    }
    return 0.0;
#endif
}

std::vector<ProcessInfo> MainWindow::fetchSystemProcesses() {
    std::vector<ProcessInfo> list;
#ifdef _WIN32
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE) return list;

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(PROCESSENTRY32W);

    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);
    int numProcessors = std::max(1, static_cast<int>(sysInfo.dwNumberOfProcessors));

    if (Process32FirstW(hSnap, &pe)) {
        do {
            if (pe.th32ProcessID == 0) continue;
            ProcessInfo info;
            info.pid = pe.th32ProcessID;
            info.name = QString::fromWCharArray(pe.szExeFile);
            info.state = m_suspendedPids.contains(info.pid) ? "Suspended" : "Running";
            info.memoryMB = 0.0;
            info.cpuPercent = 0.0;

            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, info.pid);
            if (hProc) {
                PROCESS_MEMORY_COUNTERS pmc;
                if (GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc))) {
                    info.memoryMB = pmc.WorkingSetSize / (1024.0 * 1024.0);
                }
                FILETIME ftCreate, ftExit, ftKernel, ftUser;
                if (GetProcessTimes(hProc, &ftCreate, &ftExit, &ftKernel, &ftUser)) {
                    auto toULL = [](const FILETIME &ft) -> unsigned long long {
                        return (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
                    };
                    unsigned long long procTime = toULL(ftKernel) + toULL(ftUser);
                    if (m_prevProcTime.contains(info.pid)) {
                        unsigned long long diff = procTime - m_prevProcTime[info.pid];
                        info.cpuPercent = (diff / (20000000.0 * numProcessors)) * 100.0;
                    }
                    m_prevProcTime[info.pid] = procTime;
                }
                CloseHandle(hProc);
            }
            list.push_back(info);
        } while (Process32NextW(hSnap, &pe));
    }
    CloseHandle(hSnap);
#else
    DIR *dir = opendir("/proc");
    if (!dir) return list;
    long pageSize = sysconf(_SC_PAGESIZE);
    long ticksPerSec = sysconf(_SC_CLK_TCK);

    struct dirent *entry;
    while ((entry = readdir(dir)) != nullptr) {
        if (!std::isdigit(entry->d_name[0])) continue;
        unsigned long pid = std::strtoul(entry->d_name, nullptr, 10);
        std::string statPath = std::string("/proc/") + entry->d_name + "/stat";
        std::ifstream sf(statPath);
        std::string line;
        if (std::getline(sf, line)) {
            size_t lp = line.find('(');
            size_t rp = line.rfind(')');
            if (lp != std::string::npos && rp != std::string::npos) {
                ProcessInfo info;
                info.pid = pid;
                info.name = QString::fromStdString(line.substr(lp + 1, rp - lp - 1));
                std::istringstream rest(line.substr(rp + 2));
                char st;
                unsigned long long ppid, pgrp, session, tty, tpgid, flags, minflt, cminflt, majflt, cmajflt, utime, stime;
                long cutime, cstime, priority, nice, num_threads, itrealvalue, starttime;
                unsigned long vsize;
                long rss;
                rest >> st >> ppid >> pgrp >> session >> tty >> tpgid >> flags
                     >> minflt >> cminflt >> majflt >> cmajflt >> utime >> stime
                     >> cutime >> cstime >> priority >> nice >> num_threads >> itrealvalue >> starttime
                     >> vsize >> rss;

                info.state = (st == 'T' || m_suspendedPids.contains(pid)) ? "Suspended" : "Running";
                info.memoryMB = (rss * pageSize) / (1024.0 * 1024.0);
                unsigned long long totalTicks = utime + stime;
                if (m_prevProcTime.contains(pid)) {
                    double secDiff = (totalTicks - m_prevProcTime[pid]) / (double)ticksPerSec;
                    info.cpuPercent = (secDiff / 2.0) * 100.0;
                } else {
                    info.cpuPercent = 0.0;
                }
                m_prevProcTime[pid] = totalTicks;
                list.push_back(info);
            }
        }
    }
    closedir(dir);
#endif
    std::sort(list.begin(), list.end(), [](const ProcessInfo &a, const ProcessInfo &b) {
        return a.memoryMB > b.memoryMB;
    });
    return list;
}
