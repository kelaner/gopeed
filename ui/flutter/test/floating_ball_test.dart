import 'package:flutter_test/flutter_test.dart';
import 'package:gopeed/api/model/downloader_config.dart';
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

void main() {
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
