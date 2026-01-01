#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QHeaderView>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , serial(new QSerialPort(this))
{
    ui->setupUi(this);
    
    // Initialize UI
    // Set specific resize modes for columns to optimize space
    ui->tableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    // The last column (Cell Voltages) gets the remaining space
    ui->tableWidget->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    
    // Populate ports
    on_btnRefresh_clicked();
    
    // Connect serial signal
    connect(serial, &QSerialPort::readyRead, this, &MainWindow::readData);
}

MainWindow::~MainWindow()
{
    if (serial->isOpen())
        serial->close();
    delete ui;
}

void MainWindow::on_btnRefresh_clicked()
{
    ui->cbPort->clear();
    const auto infos = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : infos) {
        ui->cbPort->addItem(info.portName());
    }
}

void MainWindow::on_btnSetWifi_clicked()
{
    if (!serial->isOpen()) {
        QMessageBox::warning(this, "Warning", "Serial port is not open!");
        return;
    }

    QString ssid = ui->leSSID->text();
    QString password = ui->lePassword->text();

    if (ssid.isEmpty()) {
        QMessageBox::warning(this, "Warning", "SSID cannot be empty!");
        return;
    }

    QJsonObject json;
    json["command"] = 1;
    json["SSID"] = ssid;
    json["password"] = password;

    QJsonDocument doc(json);
    QByteArray data = doc.toJson(QJsonDocument::Compact);

    if (serial->write(data) == -1) {
        logMessage("Error sending data: " + serial->errorString());
    } else {
        logMessage("Sent WiFi Config: " + QString::fromUtf8(data));
    }
}

void MainWindow::on_btnOpen_clicked()
{
    if (serial->isOpen()) {
        serial->close();
        ui->btnOpen->setText("Open Serial Port");
        ui->cbPort->setEnabled(true);
        ui->cbBaud->setEnabled(true);
        ui->btnRefresh->setEnabled(true);
        logMessage("Serial port closed.");
    } else {
        if (ui->cbPort->count() == 0) {
            QMessageBox::warning(this, "Warning", "No serial ports found!");
            return;
        }
        
        serial->setPortName(ui->cbPort->currentText());
        serial->setBaudRate(ui->cbBaud->currentText().toInt());
        
        if (serial->open(QIODevice::ReadWrite)) {
            ui->btnOpen->setText("Close Serial Port");
            ui->cbPort->setEnabled(false);
            ui->cbBaud->setEnabled(false);
            ui->btnRefresh->setEnabled(false);
            logMessage("Serial port opened: " + serial->portName());
        } else {
            QMessageBox::critical(this, "Error", "Failed to open serial port!");
        }
    }
}

void MainWindow::readData()
{
    QByteArray data = serial->readAll();
    // logMessage("Received: " + QString::fromUtf8(data)); // Optional: log raw data
    
    buffer.append(data);
    
    // Simple JSON extraction logic
    // This assumes JSON objects are not nested within other strings and are somewhat well-formed
    while (true) {
        int startIndex = buffer.indexOf('{');
        if (startIndex == -1) {
            // No start of JSON found, discard garbage if buffer gets too big
            if (buffer.size() > 4096) buffer.clear();
            break;
        }
        
        // Try to find the matching closing brace
        int braceCount = 0;
        int endIndex = -1;
        for (int i = startIndex; i < buffer.size(); ++i) {
            if (buffer[i] == '{') braceCount++;
            else if (buffer[i] == '}') braceCount--;
            
            if (braceCount == 0) {
                endIndex = i;
                break;
            }
        }
        
        if (endIndex != -1) {
            // Found a complete JSON object
            QByteArray jsonBytes = buffer.mid(startIndex, endIndex - startIndex + 1);
            parseJson(jsonBytes);
            
            // Remove processed data
            buffer.remove(0, endIndex + 1);
        } else {
            // Incomplete JSON, wait for more data
            break;
        }
    }
}

void MainWindow::parseJson(const QByteArray &data)
{
    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) {
        logMessage("JSON Parse Error: " + error.errorString());
        return;
    }
    
    if (doc.isObject()) {
        QJsonObject root = doc.object();
        if (root.contains("devices") && root["devices"].isArray()) {
            updateTable(root["devices"].toArray());
            logMessage("Data updated successfully.");
        }
    }
}

void MainWindow::updateTable(const QJsonArray &devices)
{
    ui->tableWidget->setRowCount(0); // Clear old data
    
    // Update Gateway Mode from the first device (assuming it's the same for all)
    if (!devices.isEmpty()) {
        QJsonObject firstDevice = devices[0].toObject();
        QJsonArray services = firstDevice["services"].toArray();
        if (!services.isEmpty()) {
            QJsonObject props = services[0].toObject()["properties"].toObject();
            if (props.contains("iswifi")) {
                int isWifi = props["iswifi"].toInt();
                ui->lblMode->setText(isWifi == 1 ? "WiFi" : "4G");
            }
        }
    }
    
    for (const QJsonValue &val : devices) {
        if (!val.isObject()) continue;
        QJsonObject device = val.toObject();
        QString deviceId = device["device_id"].toString();
        
        QJsonArray services = device["services"].toArray();
        if (services.isEmpty()) continue;
        
        // Assume first service contains the data
        QJsonObject service = services[0].toObject();
        QJsonObject props = service["properties"].toObject();
        
        int row = ui->tableWidget->rowCount();
        ui->tableWidget->insertRow(row);
        
        ui->tableWidget->setItem(row, 0, new QTableWidgetItem(deviceId));
        ui->tableWidget->setItem(row, 1, new QTableWidgetItem(QString::number(props["total_voltage"].toDouble(), 'f', 2)));
        ui->tableWidget->setItem(row, 2, new QTableWidgetItem(QString::number(props["current"].toDouble(), 'f', 2)));
        ui->tableWidget->setItem(row, 3, new QTableWidgetItem(QString::number(props["SOC"].toInt())));
        
        // Temperatures
        QJsonArray temps = props["temperature"].toArray();
        QStringList tempList;
        for (const auto &t : temps) tempList << QString::number(t.toDouble(), 'f', 1);
        ui->tableWidget->setItem(row, 4, new QTableWidgetItem(tempList.join(", ")));
        
        // Cell Voltages
        QJsonArray cells = props["cell_voltages"].toArray();
        QString cellDisplayStr;
        for (int i = 0; i < cells.size(); ++i) {
            if (i > 0) {
                // Insert a newline every 6 cells for better visibility
                if (i % 6 == 0) cellDisplayStr += "\n";
                else cellDisplayStr += ", ";
            }
            cellDisplayStr += QString::number(cells[i].toDouble(), 'f', 2);
        }
        
        QTableWidgetItem *cellItem = new QTableWidgetItem(cellDisplayStr);
        cellItem->setToolTip(cellDisplayStr); // Add tooltip for full view
        ui->tableWidget->setItem(row, 5, cellItem);
    }
    
    // Adjust row heights to fit the multi-line content
    ui->tableWidget->resizeRowsToContents();
}

void MainWindow::logMessage(const QString &msg)
{
    QString timestamp = QDateTime::currentDateTime().toString("HH:mm:ss.zzz");
    ui->textEditLog->append(QString("[%1] %2").arg(timestamp, msg));
}
