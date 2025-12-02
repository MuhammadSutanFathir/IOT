import 'package:flutter/material.dart';

class AppSwitchTile extends StatelessWidget {
  final String title;
  final String? subtitle;
  final bool value;
  final bool enabled;
  final ValueChanged<bool> onChanged;

  const AppSwitchTile({
    super.key,
    required this.title,
    this.subtitle,
    required this.value,
    this.enabled = true,
    required this.onChanged,
  });

  @override
  Widget build(BuildContext context) {
    return ListTile(
      title: Text(
        title,
        style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w600),
      ),
      subtitle: subtitle != null ? Text(subtitle!) : null,

      // Switch di sisi kanan
      trailing: Switch(
        value: value,
        onChanged: enabled ? onChanged : null,
      ),

      // Klik satu tile juga mengubah nilai
      onTap: enabled
          ? () => onChanged(!value)
          : null,
    );
  }
}
