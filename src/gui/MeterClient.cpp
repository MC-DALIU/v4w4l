// SPDX-License-Identifier: GPL-3.0-only
#include "MeterClient.h"
#include <QJsonDocument>
#include <cmath>
namespace v4w::gui {
MeterClient::MeterClient(QObject *parent):QObject(parent) {
    timer_.setInterval(33);
    timer_.setTimerType(Qt::CoarseTimer);
    connect(&timer_,&QTimer::timeout,this,[this]{tick();});
    connect(&socket_,&QLocalSocket::connected,this,[this]{pending_=false;buffer_.clear();});
    connect(&socket_,&QLocalSocket::readyRead,this,[this]{readReplies();});
    connect(&socket_,&QLocalSocket::disconnected,this,[this]{pending_=false;buffer_.clear();if(onPeaks)onPeaks(0,0);if(onUnavailable)onUnavailable();});
}
MeterClient::~MeterClient(){onPeaks={};onStereoPeaks={};onUnavailable={};socket_.disconnect(this);socket_.abort();}
void MeterClient::start(const QString &path){path_=path;setActive(true);}
void MeterClient::setActive(bool active){
    if(active_==active)return;
    active_=active;
    if(active){timer_.start();tick();}
    else{timer_.stop();pending_=false;socket_.abort();}
}
void MeterClient::tick(){
    if(!active_||path_.isEmpty()||unsupported_)return;
    if(socket_.state()==QLocalSocket::UnconnectedState){
        if(!reconnectAge_.isValid()||reconnectAge_.elapsed()>=1500){reconnectAge_.start();socket_.connectToServer(path_);}
        return;
    }
    if(socket_.state()!=QLocalSocket::ConnectedState)return;
    if(pending_){if(outstandingAge_.elapsed()>1500){pending_=false;socket_.abort();}return;}
    requestId_=QString::number(++nextId_);pending_=true;outstandingAge_.start();
    socket_.write(QJsonDocument(QJsonObject{{"cmd","meters"},{"request_id",requestId_}}).toJson(QJsonDocument::Compact)+'\n');
}
void MeterClient::readReplies(){
    buffer_+=socket_.readAll();
    if(buffer_.size()>16384){socket_.abort();buffer_.clear();return;}
    while(buffer_.contains('\n')){
        const auto end=buffer_.indexOf('\n');const auto line=buffer_.left(end);buffer_.remove(0,end+1);
        const auto reply=QJsonDocument::fromJson(line).object();
        if(!pending_||reply.value("request_id").toString()!=requestId_)continue;
        pending_=false;
        if(!reply.value("ok").toBool()){
            // Older daemon: preserve slow get() readings instead of flooding it.
            unsupported_=true;timer_.stop();socket_.abort();return;
        }
        auto finite=[](const QJsonValue &v){double x=v.toDouble();return float(std::isfinite(x)&&x>=0?x:0);};
        if(onPeaks)onPeaks(finite(reply.value("input_peak")),finite(reply.value("output_peak")));
        if(reply.contains("input_peak_l")&&reply.contains("input_peak_r")&&reply.contains("output_peak_l")&&reply.contains("output_peak_r")){
            if(onStereoPeaks)onStereoPeaks(finite(reply.value("input_peak_l")),finite(reply.value("input_peak_r")),finite(reply.value("output_peak_l")),finite(reply.value("output_peak_r")));
        }else if(onUnavailable)onUnavailable();
    }
}
}
