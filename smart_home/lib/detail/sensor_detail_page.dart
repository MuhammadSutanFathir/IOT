import 'package:cloud_firestore/cloud_firestore.dart';
import 'package:flutter/material.dart';

class SensorDetailPage extends StatefulWidget {
  final String sensorType;
  final String sensorTitle;
  final IconData icon;

  const SensorDetailPage({
    super.key,
    required this.sensorType,
    required this.sensorTitle,
    required this.icon,
  });

  @override
  State<SensorDetailPage> createState() => _SensorDetailPageState();
}

class _SensorDetailPageState extends State<SensorDetailPage> {
  String get dataField {
    switch (widget.sensorType) {
      case 'ultrasonic':
        return 'ultrasonic_cm';
      case 'flame':
        return 'flame';
      case 'ldr':
        return 'ldr_raw';
      case 'mq7':
        return 'mq7_raw';
      case 'pir':
        return 'pir';
      case 'dht':
        return 'temp_c';
      default:
        return 'ultrasonic_cm';
    }
  }

  Stream<List<Map<String, dynamic>>> getSensorHistory() {
    return FirebaseFirestore.instance
        .collection('sensors_data')
        .orderBy('timestamp', descending: true)
        .limit(50)
        .snapshots()
        .map((snapshot) => snapshot.docs.map((doc) => doc.data()).toList());
  }

  String formatValue(dynamic value, dynamic extra, String type) {
    if (value == null) return 'N/A';
    switch (type) {
      case 'ultrasonic':
        return '${value.toStringAsFixed(1)} cm';
      case 'flame':
        return value == 1 ? 'Terdeteksi' : 'Tidak Terdeteksi';
      case 'ldr':
        return '$value Ohm';
      case 'mq7':
        return '$value ppm';
      case 'pir':
        return value == 1 ? 'Gerakan Terdeteksi' : 'Tidak Ada Gerakan';
      case 'dht':
        return '${value.toStringAsFixed(1)} °C / ${extra?.toStringAsFixed(1) ?? 'N/A'}%';
      default:
        return value.toString();
    }
  }

  String getStatus(dynamic value, String type) {
    switch (type) {
      case 'ultrasonic':
        return value < 10 ? 'Bahaya' : 'Normal';
      case 'flame':
        return value == 1 ? 'Bahaya' : 'Normal';
      case 'ldr':
        return value < 1000 ? 'Warning' : 'Normal';
      case 'mq7':
        return value > 2000 ? 'Bahaya' : 'Normal';
      case 'pir':
        return value == 1 ? 'Aktif' : 'Normal';
      case 'dht':
        return value > 35 ? 'Bahaya' : 'Normal';
      default:
        return 'Normal';
    }
  }

  Color getColorFromStatus(String status) {
    switch (status.toLowerCase()) {
      case 'bahaya':
      case 'tidak aktif':
        return Colors.red;
      case 'warning':
        return Colors.orange;
      case 'aktif':
      case 'normal':
      default:
        return Colors.green;
    }
  }

  Widget buildSensorRule(String type) {
    String sensor = '';
    String trigger = '';
    String action = '';

    switch (type) {
      case 'ultrasonic':
        sensor = 'Ultrasonic';
        trigger = 'Jarak < 10 cm';
        action = 'Bahaya → Buzzer pulse';
        break;
      case 'flame':
        sensor = 'Flame';
        trigger = 'HIGH';
        action = 'Bahaya → Buzzer 10 detik & LCD API TERDETEKSI';
        break;
      case 'ldr':
        sensor = 'LDR';
        trigger = 'ldr_raw < 1000';
        action = 'Warning → Lampu otomatis';
        break;
      case 'mq7':
        sensor = 'MQ7 (CO)';
        trigger = 'mq7_raw > 2000';
        action = 'Bahaya → Buzzer & Fan';
        break;
      case 'pir':
        sensor = 'PIR';
        trigger = 'Gerakan Terdeteksi (1)';
        action = 'Aktif → Servo 90°';
        break;
      case 'dht':
        sensor = 'DHT11';
        trigger = 'temp_c > 35°C';
        action = 'Bahaya → LCD menampilkan suhu & kelembaban';
        break;
      default:
        sensor = 'Unknown';
        trigger = '-';
        action = '-';
    }

    return Container(
      padding: EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: Colors.blue.shade50,
        borderRadius: BorderRadius.circular(12),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(
            'Sensor: $sensor',
            style: TextStyle(fontWeight: FontWeight.bold),
          ),
          SizedBox(height: 4),
          Text('Trigger / Nilai: $trigger'),
          SizedBox(height: 4),
          Text('Aksi / Catatan: $action'),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: Text(widget.sensorTitle)),
      body: SingleChildScrollView(
        child: Column(
          children: [
            // Header Card tanpa toggle
            Container(
              margin: EdgeInsets.all(16),
              padding: EdgeInsets.all(20),
              decoration: BoxDecoration(
                color: Colors.white,
                borderRadius: BorderRadius.circular(16),
                boxShadow: [
                  BoxShadow(
                    color: Colors.black.withOpacity(0.1),
                    blurRadius: 10,
                    offset: Offset(0, 4),
                  ),
                ],
              ),
              child: Column(
                children: [
                  Icon(widget.icon, size: 64, color: Colors.blue),
                  SizedBox(height: 16),
                  Text(
                    widget.sensorTitle,
                    style: TextStyle(fontSize: 24, fontWeight: FontWeight.bold),
                  ),
                ],
              ),
            ),
            Container(
              margin: EdgeInsets.all(16),
              padding: EdgeInsets.all(16),
              decoration: BoxDecoration(
                color: Colors.white,
                borderRadius: BorderRadius.circular(16),
                boxShadow: [
                  BoxShadow(
                    color: Colors.black.withOpacity(0.1),
                    blurRadius: 10,
                    offset: Offset(0, 4),
                  ),
                ],
              ),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    'Rule Sensor',
                    style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
                  ),
                  SizedBox(height: 12),
                  buildSensorRule(widget.sensorType),
                ],
              ),
            ),
            // Tabel Data Historis
            Container(
              margin: EdgeInsets.all(16),
              padding: EdgeInsets.all(16),
              decoration: BoxDecoration(
                color: Colors.white,
                borderRadius: BorderRadius.circular(16),
                boxShadow: [
                  BoxShadow(
                    color: Colors.black.withOpacity(0.1),
                    blurRadius: 10,
                    offset: Offset(0, 4),
                  ),
                ],
              ),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    'Data Historis (50 terakhir)',
                    style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
                  ),
                  SizedBox(height: 16),
                  StreamBuilder<List<Map<String, dynamic>>>(
                    stream: getSensorHistory(),
                    builder: (context, snapshot) {
                      if (!snapshot.hasData || snapshot.data!.isEmpty) {
                        return Center(child: Text('Tidak ada data'));
                      }

                      var history = snapshot.data!;
                      return ListView.builder(
                        physics: NeverScrollableScrollPhysics(),
                        shrinkWrap: true,
                        itemCount: history.length,
                        itemBuilder: (context, index) {
                          var data = history[index];
                          var timestamp = data['timestamp'] ?? '';
                          var value = data[dataField];
                          var extra = widget.sensorType == 'dht'
                              ? data['humidity']
                              : null;

                          String status = getStatus(value, widget.sensorType);

                          return Card(
                            margin: EdgeInsets.symmetric(vertical: 6),
                            shape: RoundedRectangleBorder(
                              borderRadius: BorderRadius.circular(12),
                            ),
                            child: ListTile(
                              contentPadding: EdgeInsets.symmetric(
                                horizontal: 16,
                                vertical: 8,
                              ),
                              title: Text(
                                timestamp.toString().substring(0, 19),
                                style: TextStyle(fontSize: 12),
                              ),
                              subtitle: Text(
                                formatValue(value, extra, widget.sensorType),
                                style: TextStyle(fontSize: 14),
                              ),
                              trailing: Container(
                                width: 70,
                                padding: EdgeInsets.symmetric(
                                  horizontal: 6,
                                  vertical: 4,
                                ),
                                decoration: BoxDecoration(
                                  color: getColorFromStatus(
                                    status,
                                  ).withOpacity(0.2),
                                  borderRadius: BorderRadius.circular(8),
                                ),
                                child: Center(
                                  child: Text(
                                    status.toUpperCase(),
                                    style: TextStyle(
                                      color: getColorFromStatus(status),
                                      fontWeight: FontWeight.bold,
                                      fontSize: 10,
                                    ),
                                  ),
                                ),
                              ),
                            ),
                          );
                        },
                      );
                    },
                  ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}
