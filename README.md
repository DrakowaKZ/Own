# Own

Игра с открытым миром и силами в стиле аниме, для игры с друзьями. Движок: [O3DE](https://github.com/o3de/o3de) 26.10.

Основа — [o3de-multiplayersample](https://github.com/o3de/o3de-multiplayersample/tree/2610.0), тег `2610.0`. Здесь лежат только наши файлы и изменённые файлы основы: папка `game` повторяет её структуру и копируется поверх неё.

Файлы основы распространяются по лицензии Apache-2.0 или MIT, авторы — Contributors to the Open 3D Engine Project.

## Силы

| Клавиша | Сила | Энергия | Перезарядка |
| --- | --- | --- | --- |
| Q | Рывок | 15 | 0,8 с |
| F | Огненный шар | 20 | 0,6 с |
| R | Щит: 3 секунды без урона | 30 | 8 с |
| C | Удар молнии по области | 45 | 5 с |

Энергии 100, она восстанавливается по 14 в секунду. Все числа — в таблице [`PowerTypes.cpp`](game/Gem/Code/Source/Powers/PowerTypes.cpp). Новая сила — это значение в `PowerId`, строка в таблице и клавиша в [`player.inputbindings`](game/InputBindings/player.inputbindings); новый вид поведения потребует ещё и кода в `PlayerPowersComponent.cpp`.

## Камера

Колесо мыши приближает и отдаляет камеру, от 1,2 до 8 метров. На прицел это не влияет.

## Оружие

| Клавиша | Оружие | Левая кнопка мыши, серия из трёх ударов |
| --- | --- | --- |
| 1 | Меч | два быстрых удара и выпад сверху |
| 2 | Посох | два магических снаряда и один большой |
| 3 | Молот | два широких замаха и удар в землю с волной |
| 4 | Лук | две быстрые стрелы и одна усиленная |

Числа — в [`ArsenalTypes.cpp`](game/Gem/Code/Source/Arsenal/ArsenalTypes.cpp), движения людей — в [`RecordedMotions.cpp`](game/Gem/Code/Source/Arsenal/RecordedMotions.cpp), запасные движения без файлов Mixamo — в [`WeaponPose.cpp`](game/Gem/Code/Source/Arsenal/WeaponPose.cpp). Модели создаёт [`make_weapons.py`](tools/make_weapons.py): `python tools/make_weapons.py game/Weapons`. Меню открывают Esc и F10, клавиша 1 теперь занята мечом.

## Первая зона: окраина Астаны и степь

Уровень `Levels/Steppe1`, 1024 × 1024 м: панельный квартал, обрыв эстакады, застава, мост через замёрзшую реку, юрты, каменный круг, арена у разлома и пост «Архонта». Пока это рельеф и простые модели, врагов ещё нет. Всё создаёт [`make_zone1.py`](tools/make_zone1.py): `python tools/make_zone1.py game`. Числа карты лежат в начале файла; готовые файлы руками не правят.

Запуск: сервер берёт `launch_server_zone1.cfg` вместо `launch_server.cfg`, клиент запускается как обычно. Старая карта осталась прежней. [`check_zone1.py`](tools/check_zone1.py) проверяет, что обработчик ассетов сделал все файлы зоны: `python tools/check_zone1.py <папка игры>`.

## Персонаж и движения людей

Персонаж Kachujin и записи движений — с [mixamo.com](https://www.mixamo.com). Сами файлы нельзя выкладывать, поэтому их нет в репозитории: каждый скачивает их под своим входом. Без них игра работает с манекеном и движениями, нарисованными кодом.

1. Персонаж `Kachujin`: FBX Binary, T-pose.
2. Наборы `Pro Sword and Shield Pack`, `Pro Melee Axe Pack`, `Pro Magic Pack`, `Pro Longbow Pack`: FBX Binary, 30 fps, Without Skin. Распаковать каждый в папку с его именем рядом с персонажем.
3. `python tools/install_humans.py "<папка с файлами>" <папка игры>` раскладывает их в папку `Humans` игры и достаёт текстуры. Потом нужна обработка ассетов.
