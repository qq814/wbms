#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>
#include <QMessageBox>
#include <QDateTime>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void on_btnOpen_clicked();
    void on_btnRefresh_clicked();
    void on_btnSetWifi_clicked();
    void readData();

private:
    Ui::MainWindow *ui;
    QSerialPort *serial;
    QByteArray buffer;
    void parseJson(const QByteArray &data);
    void updateTable(const QJsonArray &devices);
    void logMessage(const QString &msg);
};
#endif // MAINWINDOW_H
