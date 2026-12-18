import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../../../app/application/app_runtime_controller.dart';
import '../../../core/utils/byte_size_formatter.dart';
import '../../../core/utils/transfer_rate_formatter.dart';
import '../../../l10n/l10n.dart';
import '../../tasks/application/tasks_controller.dart';
import '../../tasks/domain/task_record.dart';

typedef BallSnapshot = ({int percent, int count, int bytes, int total, int speed});

class BallTracker {
  Set<String> _running = {};

  // -1 means indeterminate. Only an explicit transition to done can produce 100.
  BallSnapshot? update(TasksState state) {
    final running = <String>{};
    final finished = <String>{};
    var bytes = 0, total = 0, speed = 0;
    var known = true;
    for (final task in state.allTasks) {
      if (task.isGroup) continue;
      if (task.status == TaskStatus.completed && _running.contains(task.id)) finished.add(task.id);
      if (task.status != TaskStatus.downloading || task.waiting) continue;
      running.add(task.id);
      final size = task.totalBytes ?? 0;
      final received = task.downloadedBytes ?? 0;
      if (size <= 0 || received > size) known = false;
      total += size;
      if (received > 0) bytes += received;
      if ((task.speedBytes ?? 0) > 0) speed += task.speedBytes!;
    }
    final done = _running.isNotEmpty && finished.length == _running.length;
    _running = running;
    if (running.isEmpty) {
      return done ? (percent: 100, count: finished.length, bytes: 0, total: 0, speed: 0) : null;
    }
    return (
      percent: known ? (bytes * 100 ~/ total).clamp(0, 99) : -1,
      count: running.length,
      bytes: bytes,
      total: known ? total : 0,
      speed: speed,
    );
  }
}

const _channel = MethodChannel('gopeed/floating_ball');

Future<void> _send(String action, [List<Object>? data]) async {
  try {
    await _channel.invokeMethod<void>(action, data);
  } on PlatformException catch (error) {
    debugPrint('Floating ball: ${error.code}');
  } on MissingPluginException {
    debugPrint('Floating ball unavailable');
  }
}

final floatingBallProvider = Provider<void>((ref) {
  if (kIsWeb || defaultTargetPlatform != TargetPlatform.windows) return;
  final enabled = ref.watch(
    appRuntimeControllerProvider.select((s) => s.value?.downloaderConfig.extra.floatingDownloadBall ?? false),
  );
  if (!enabled) return;
  final tracker = BallTracker();
  Timer? completion;
  var visible = false;
  void hide() {
    completion?.cancel();
    if (visible) unawaited(_send('hide'));
    visible = false;
  }

  ref.onDispose(hide);
  ref.listen(tasksControllerProvider, (_, next) {
    if (next.isLoading) return;
    final tasks = next.value;
    if (next.hasError || tasks == null || tasks.lastError != null) return hide();
    final data = tracker.update(tasks);
    if (data == null) {
      if (completion?.isActive != true) hide();
      return;
    }
    completion?.cancel();
    final locale = ref.read(appRuntimeControllerProvider).value?.downloaderConfig.extra.locale ?? '';
    final strings = appLocalizationsFor(locale);
    final done = data.percent == 100;
    final rate = TransferRateFormatter.format(data.speed).text;
    final total = data.total > 0 ? ByteSizeFormatter.format(data.total) : strings.unknown;
    final detail = done
        ? strings.completed
        : '${strings.downloading} (${data.count})\n${ByteSizeFormatter.format(data.bytes)} / $total · $rate';
    visible = true;
    unawaited(_send('show', [data.percent, done ? strings.completed : rate, detail]));
    if (done) completion = Timer(const Duration(milliseconds: 2700), hide);
  }, fireImmediately: true);
});
