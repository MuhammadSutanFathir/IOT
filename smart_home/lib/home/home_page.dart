import 'package:cloud_firestore/cloud_firestore.dart';
import 'package:flutter/material.dart';
import 'package:smart_home/detail/sensor_detail_page.dart';
import 'package:smart_home/widget/sensor_card_widget.dart';

class HomePage extends StatefulWidget {
  const HomePage({super.key});

  @override
  State<HomePage> createState() => _HomePageState();
}

class _HomePageState extends State<HomePage> {
  void navigateToDetail(String type, String title, IconData icon) {
    Navigator.of(context).push(
      MaterialPageRoute(
        builder: (context) =>
            SensorDetailPage(sensorType: type, sensorTitle: title, icon: icon),
      ),
    );
  }

  Stream<Map<String, dynamic>> getSensorData() {
    return FirebaseFirestore.instance
        .collection('sensors_data')
        .orderBy('timestamp', descending: true)
        .limit(1)
        .snapshots()
        .map((snapshot) {
          if (snapshot.docs.isNotEmpty) {
            return snapshot.docs.first.data();
          }
          return {};
        });
  }

  // Mengubah sensor value menjadi status string
  String getSensorStatus(String type, dynamic value) {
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

  // Mengubah status string menjadi Color
  Color getStatusColorFromString(String status) {
    switch (status.toLowerCase()) {
      case 'normal':
      case 'aktif':
        return Colors.green;
      case 'warning':
        return Colors.orange;
      case 'bahaya':
      case 'tidak aktif':
        return Colors.red;
      default:
        return Colors.grey;
    }
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text("IoT Dashboard")),
      body: SingleChildScrollView(
        padding: const EdgeInsets.all(16),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            const Text(
              "Sensor",
              style: TextStyle(fontSize: 20, fontWeight: FontWeight.bold),
            ),
            const SizedBox(height: 12),
            StreamBuilder<Map<String, dynamic>>(
              stream: getSensorData(),
              builder: (context, snapshot) {
                if (snapshot.connectionState == ConnectionState.waiting) {
                  return Center(child: CircularProgressIndicator());
                }

                if (!snapshot.hasData || snapshot.data!.isEmpty) {
                  return Center(child: Text("Tidak ada data sensor"));
                }

                var data = snapshot.data!;

                // Ambil data sensor
                double ultrasonic = (data['ultrasonic_cm'] ?? 0).toDouble();
                int flame = data['flame'] ?? 0;
                int ldr = data['ldr_raw'] ?? 0;
                int mq7 = data['mq7_raw'] ?? 0;
                int pir = data['pir'] ?? 0;
                double temp = (data['temp_c'] ?? 0).toDouble();
                double humidity = (data['humidity'] ?? 0).toDouble();

                return GridView(
                  physics: NeverScrollableScrollPhysics(),
                  shrinkWrap: true,
                  gridDelegate: SliverGridDelegateWithFixedCrossAxisCount(
                    crossAxisCount: 2,
                    crossAxisSpacing: 12,
                    mainAxisSpacing: 12,
                    childAspectRatio: 0.7,
                  ),
                  children: [
                    SensorCardWidget(
                      icon: Icons.social_distance,
                      title: "Ultrasonik",
                      value: "${ultrasonic.toStringAsFixed(1)} cm",
                      status: getSensorStatus('ultrasonic', ultrasonic),
                      statusColor: getStatusColorFromString(
                        getSensorStatus('ultrasonic', ultrasonic),
                      ),
                      onDetail: () => navigateToDetail(
                        'ultrasonic',
                        'Sensor Ultrasonik',
                        Icons.social_distance,
                      ),
                    ),
                    SensorCardWidget(
                      icon: Icons.local_fire_department,
                      title: "Sensor Api",
                      value: flame == 1 ? "Terdeteksi" : "Tidak Terdeteksi",
                      status: getSensorStatus('flame', flame),
                      statusColor: getStatusColorFromString(
                        getSensorStatus('flame', flame),
                      ),
                      onDetail: () => navigateToDetail(
                        'flame',
                        'Sensor Api',
                        Icons.local_fire_department,
                      ),
                    ),
                    SensorCardWidget(
                      icon: Icons.light_mode,
                      title: "LDR",
                      value: "$ldr Ohm",
                      status: getSensorStatus('ldr', ldr),
                      statusColor: getStatusColorFromString(
                        getSensorStatus('ldr', ldr),
                      ),
                      onDetail: () => navigateToDetail(
                        'ldr',
                        'Sensor LDR',
                        Icons.light_mode,
                      ),
                    ),
                    SensorCardWidget(
                      icon: Icons.air,
                      title: "MQ7",
                      value: "$mq7 ppm",
                      status: getSensorStatus('mq7', mq7),
                      statusColor: getStatusColorFromString(
                        getSensorStatus('mq7', mq7),
                      ),
                      onDetail: () =>
                          navigateToDetail('mq7', 'Sensor MQ7', Icons.air),
                    ),
                    SensorCardWidget(
                      icon: Icons.run_circle,
                      title: "PIR",
                      value: pir == 1
                          ? "Gerakan Terdeteksi"
                          : "Tidak Ada Gerakan",
                      status: getSensorStatus('pir', pir),
                      statusColor: getStatusColorFromString(
                        getSensorStatus('pir', pir),
                      ),
                      onDetail: () => navigateToDetail(
                        'pir',
                        'Sensor PIR',
                        Icons.run_circle,
                      ),
                    ),
                    SensorCardWidget(
                      icon: Icons.thermostat,
                      title: "DHT11",
                      value:
                          "${temp.toStringAsFixed(1)}°C / ${humidity.toStringAsFixed(1)}%",
                      status: getSensorStatus('dht', temp),
                      statusColor: getStatusColorFromString(
                        getSensorStatus('dht', temp),
                      ),
                      onDetail: () => navigateToDetail(
                        'dht',
                        'Sensor DHT11',
                        Icons.thermostat,
                      ),
                    ),
                  ],
                );
              },
            ),
          ],
        ),
      ),
    );
  }
}
