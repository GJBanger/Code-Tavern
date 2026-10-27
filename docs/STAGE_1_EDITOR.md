# Этап 1: локальная проверка UE 5.7 (Windows)

## Сборка
1. Закройте Unreal Editor. Для обновлённого checkout выберите у CodeTavern.uproject «Generate Visual Studio project files».
2. В Visual Studio соберите CodeTavernEditor, Development Editor / Win64 с установленными инструментами C++ для UE 5.7. Откройте проект. Это первая настоящая проверка UHT и компиляции; в облаке они не запускались.

## Контент и уровень
1. Создайте Blueprint `BP_TavernRobot`, родитель **TavernRobot** (C++ `ATavernRobot`). Добавлять компоненты не нужно: Capsule, CharacterMovement, Body, Eye, Camera уже созданы C++.
2. В Class Defaults проверьте: AI Controller Class = RobotAIController, Auto Possess AI = Placed in World or Spawned, Auto Possess Player = Disabled. CharacterMovement: Max Walk Speed = 250, Orient Rotation to Movement = true. Capsule Radius = 34, Half Height = 50. Camera: Orthographic, Ortho Width = 2400, Location = (0,0,1500), Rotation = (-90,0,0), Absolute Rotation включена.
3. Для контраста создайте простые материалы M_Robot (Base Color 0.12,0.25,0.45) и M_Eye (Base Color 1,1,1). Назначьте Body и Eye соответственно. Меш Sphere уже назначен обоим в C++; коллизия визуальных компонентов отключена.
4. Создайте **Basic** уровень `Content/Maps/L_RobotTest`. Удалите исходный Floor, добавьте Cube: Location (0,0,-50), Scale (30,30,1), Mobility Static, Collision Preset BlockAll. Верх пола будет Z=0. Оставьте освещение Basic уровня.
5. Разместите один BP_TavernRobot: Location (0,0,52), Rotation (0,0,0). Не включайте Auto Receive Input.
6. Добавьте Nav Mesh Bounds Volume: Location (0,0,100), Scale (20,20,5). Увеличьте Bounds при необходимости, чтобы они покрывали весь пол. Build → Build Paths; клавиша P должна показать зелёную поверхность под роботом и целью (800,0,0).
7. Создайте `BP_TavernGameMode`, родитель **TavernGameMode**. Default Pawn Class = **None**, Player Controller Class = PlayerController. Робот не является Default Pawn игрока: размещённый Character автоматически получает AIController.
8. World Settings → GameMode Override = BP_TavernGameMode. Project Settings → Maps & Modes → Default GameMode = BP_TavernGameMode; Editor Startup Map и Game Default Map = L_RobotTest. Нативный GameMode также уже назначен в DefaultEngine.ini. Сохраните карту и Blueprint.

## Вызов настоящего API без отдельного тестового контроллера
Используйте Level Blueprint только как вызывающую сторону команд, без ввода с клавиатуры и без отдельной системы управления. Эти же функции и событие останутся доступны будущему исполнителю.

1. Выделите робота на карте, откройте Level Blueprint и создайте `Create a Reference to BP_TavernRobot`.
2. `Event BeginPlay → Delay (0.2) → Move To Point` (Target = ссылка на робота, вектор **(800,0,0)**). Из Return Value сделайте enum → String → Print String. Включите Print to Log. Нужен узел интерфейса Robot|Commands, а не AI MoveTo.
3. Для результата: от ссылки робота создайте `Bind Event to On Move Finished`, привяжите Custom Event с параметром Outcome; enum → String → Print String с Print to Log. Исполнение Bind поставьте **до Delay и Move To Point**.
4. Play → Selected Viewport, режим Play (не Simulate), один игрок. Камера смотрит сверху и следует за роботом. Ожидается Started, затем Reached примерно через 3.2 секунды; робот останавливается около цели с допуском 5 см.
5. Для остановки после Move To Point добавьте `Delay (1.0) → Stop Robot` с той же ссылкой. Ожидается Stopped, движение прекращается около X=250, позднего Reached быть не должно. Второй Stop Robot не создаёт второго события. Затем новая Move To Point должна снова работать. Для проверки достижения отключите только ветку Stop.

## Негативные проверки
Меняйте цель/сцену и запускайте PIE заново; проверяйте Return Value и OnMoveFinished в Output Log.

| Сценарий | Ожидается |
| --- | --- |
| Вторая Move To Point сразу после Started | Busy, первая команда продолжает движение |
| Повтор цели после Reached | AlreadyAtGoal, нового события нет |
| Цель (100000,0,0), вне NavMesh | Unreachable, робот не начинает движение |
| Цель (800,0,500), далеко над полом | Unreachable, цель не переносится на пол |
| Удалить NavMesh Bounds Volume и пересобрать навигацию | NoNavigation, без движения |
| В BP установить AI Controller Class = None и Auto Possess AI = Disabled | NoController; после проверки вернуть настройки |
| Стена Cube (400,0,150), Scale (1,8,3), BlockAll; Build Paths | Робот обходит препятствие, если есть зелёный обход |
| Стена на всю ширину пола: Scale (1,30,3); Build Paths | Unreachable, частичный путь не считается успехом |

NaN/Infinity в FVector возвращают InvalidTarget (проверка исходников; Blueprint обычно не позволяет задать их литералом). При динамической потере маршрута штатный PathFollowing должен завершить запрос Failed; проверьте локально с Runtime Generation = Dynamic и препятствием, перекрывающим проход после Started. Проверяйте отсутствие зависания PIE, прохождения сквозь стены и ложного Reached. Перед приёмкой сохраните результаты сборки и перечисленных сценариев; пока они не подтверждены.
