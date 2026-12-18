import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:gopeed/api/model/downloader_config.dart';
import 'package:gopeed/app/application/app_runtime_controller.dart';
import 'package:gopeed/core/common/api_server_state.dart';
import 'package:gopeed/core/common/start_config.dart';
import 'package:gopeed/features/floating_ball/application/floating_ball.dart';
import 'package:gopeed/features/tasks/application/tasks_controller.dart';
import 'package:gopeed/features/tasks/domain/task_record.dart';

TaskRecord task(
  String id, {
  int? size = 100,
  int bytes = 25,
  int speed = 7,
  bool waiting = false,
  TaskStatus status = TaskStatus.downloading,
  List<TaskRecord> members = const [],
}) => TaskRecord(
  id: id,
  name: id,
  status: status,
  downloaded: '',
  url: '',
  storagePath: '',
  files: const [],
  uploading: false,
  totalBytes: size,
  downloadedBytes: bytes,
  speedBytes: speed,
  waiting: waiting,
  isGroup: members.isNotEmpty,
  members: members,
);

class _Runtime extends AppRuntimeController {
  @override
  Future<AppRuntimeState> build() async => config(true);
  AppRuntimeState config(bool enabled) => AppRuntimeState(
    startConfig: StartConfig(),
    apiServerState: ApiServerState.fromJson({}),
    downloaderConfig: DownloaderConfig()..extra.floatingDownloadBall = enabled,
  );
  void disable() => state = AsyncData(config(false));
}

class _Tasks extends TasksController {
  @override
  Future<TasksState> build() async => TasksState(tasks: [task('a')]);
  void emit(TaskStatus status) => state = AsyncData(TasksState(tasks: [task('a', status: status)]));
}

void main() {
  testWidgets('Windows channel cancels stale completion timers, hides on pause and disable', (tester) async {
    debugDefaultTargetPlatformOverride = TargetPlatform.windows;
    final runtime = _Runtime();
    final tasks = _Tasks();
    final container = ProviderContainer(
      overrides: [
        appRuntimeControllerProvider.overrideWith(() => runtime),
        tasksControllerProvider.overrideWith(() => tasks),
      ],
    );
    const channel = MethodChannel('gopeed/floating_ball');
    final calls = <MethodCall>[];
    tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(channel, (call) async {
      calls.add(call);
      return null;
    });
    try {
      await container.read(appRuntimeControllerProvider.future);
      await container.read(tasksControllerProvider.future);
      container.listen(floatingBallProvider, (_, _) {});
      expect(calls.last.method, 'show');
      tasks.emit(TaskStatus.paused);
      expect(calls.last.method, 'hide');
      tasks.emit(TaskStatus.downloading);
      tasks.emit(TaskStatus.completed);
      expect((calls.last.arguments as List).first, 100);
      await tester.pump(const Duration(seconds: 1));
      tasks.emit(TaskStatus.completed);
      expect(calls.last.method, 'show');
      await tester.pump(const Duration(seconds: 2));
      expect(calls.last.method, 'hide');
      tasks.emit(TaskStatus.downloading);
      tasks.emit(TaskStatus.completed);
      tasks.emit(TaskStatus.downloading);
      await tester.pump(const Duration(seconds: 3));
      expect(calls.last.method, 'show');
      runtime.disable();
      container.read(floatingBallProvider);
      expect(calls.last.method, 'hide');
    } finally {
      container.dispose();
      tester.binding.defaultBinaryMessenger.setMockMethodCallHandler(channel, null);
      debugDefaultTargetPlatformOverride = null;
    }
  });
  late BallTracker tracker;
  setUp(() => tracker = BallTracker());
  BallSnapshot? update(List<TaskRecord> tasks) => tracker.update(TasksState(tasks: tasks));

  test('legacy config opts out and the switch survives serialization', () {
    final config = ExtraConfig.fromJson({});
    expect(config.floatingDownloadBall, isFalse);
    config.floatingDownloadBall = true;
    expect(ExtraConfig.fromJson(config.toJson()).floatingDownloadBall, isTrue);
  });
  test('weight active leaves by size and sum only positive download speeds', () {
    expect(update([task('a')])?.percent, 25);
    expect(
      update([
        task('group', members: [task('a'), task('b', size: 300, bytes: 175, speed: 11)]),
        task('queued', waiting: true),
        task('paused', status: TaskStatus.paused),
      ]),
      (percent: 50, count: 2, bytes: 200, total: 400, speed: 18),
    );
    expect(update([task('b', speed: -1)])?.speed, 0);
  });
  test('unknown length or exceeded hint never produces an invented percentage', () {
    for (final size in [null, 0, 20]) {
      expect(update([task('a'), task('b', size: size)])?.percent, -1);
    }
    expect(update([task('a', bytes: 100)])?.percent, 99);
  });
  test('idle, pause, cancel and failure hide without success, resume shows', () {
    expect(update([]), isNull);
    for (final next in [
      <TaskRecord>[],
      [task('a', status: TaskStatus.paused)],
      [task('a', status: TaskStatus.failed)],
      [task('a', waiting: true)],
    ]) {
      expect(update([task('a')]), isNotNull);
      expect(update(next), isNull);
    }
  });
  test('success is emitted once and requires explicit completion of all active IDs', () {
    final done = task('a', status: TaskStatus.completed);
    expect(update([done]), isNull);
    update([task('a'), task('b')]);
    expect(update([done]), isNull);
    update([task('a')]);
    expect(update([done])?.percent, 100);
    expect(update([done]), isNull);
  });
}
