// SPDX-License-Identifier: GPL-3.0-only
#include "MainWindow.h"
#include <QLabel>
#include <QProcess>
#include <QStandardPaths>

namespace v4w::gui {
void MainWindow::finishBackendRestart(const QString &message) {
    restartTimer_.stop();
    waitingForBackend_ = false;
    restarting_ = false;
    const bool refreshFormats = refreshFormatsAfterRestart_;
    refreshFormatsAfterRestart_ = false;
    restartStatus_->setText(message);
    restartStatus_->show();
    updateControlAvailability();
    if (refreshFormats && ready_ && client_.synchronized()) {
        QTimer::singleShot(0, this, [this] {
            if (client_.synchronized() && !restarting_) refreshOutputFormats();
        });
    }
}

void MainWindow::restartBackend() {
    // Leave edits to finish and be persisted before interrupting the socket.
    if (restarting_ || client_.pending()) return;
    const QString systemctl = QStandardPaths::findExecutable("systemctl");
    if (systemctl.isEmpty()) {
        finishBackendRestart("找不到 systemctl，无法重启当前用户的 v4w.service。");
        return;
    }
    restarting_ = true;
    updateControlAvailability();
    restartStatus_->setText("正在重启后端；播放可能短暂中断…");
    restartStatus_->show();

    auto *process = new QProcess(this);
    auto *commandTimeout = new QTimer(process);
    commandTimeout->setSingleShot(true);
    connect(commandTimeout,&QTimer::timeout,process,[process]{
        process->setProperty("timedOut",true);
        process->kill();
    });
    connect(process,&QProcess::errorOccurred,this,[this,process](QProcess::ProcessError error){
        if(error != QProcess::FailedToStart) return;
        finishBackendRestart("无法启动 systemctl："+process->errorString());
        process->deleteLater();
    });
    connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,
            [this,process,commandTimeout](int exitCode,QProcess::ExitStatus status){
        commandTimeout->stop();
        const bool timedOut = process->property("timedOut").toBool();
        const QString error = QString::fromLocal8Bit(process->readAllStandardError()).trimmed().left(650);
        process->deleteLater();
        if(timedOut) {
            finishBackendRestart("等待服务重启超时；systemd 可能仍在处理，请先检查 v4w.service 的用户日志。");
            return;
        }
        if(status != QProcess::NormalExit || exitCode != 0) {
            finishBackendRestart("后端重启失败。"+(error.isEmpty()?QString("退出码：%1").arg(exitCode):QString("\n")+error));
            return;
        }
        waitingForBackend_ = true;
        restartStatus_->setText("重启命令已完成，等待后端重新同步…");
        restartTimer_.start(8000);
        client_.reconnectNow();
    });
    commandTimeout->start(20000);
    process->start(systemctl,{"--user","restart","v4w.service"});
}
}
