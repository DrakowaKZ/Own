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

## Оружие

| Клавиша | Оружие | Левая кнопка мыши, серия из трёх ударов |
| --- | --- | --- |
| 1 | Меч | два быстрых удара и выпад сверху |
| 2 | Посох | два магических снаряда и один большой |
| 3 | Молот | два широких замаха и удар в землю с волной |
| 4 | Лук | две быстрые стрелы и одна усиленная |

Числа — в [`ArsenalTypes.cpp`](game/Gem/Code/Source/Arsenal/ArsenalTypes.cpp), движения всего тела для оружия и сил — в [`WeaponPose.cpp`](game/Gem/Code/Source/Arsenal/WeaponPose.cpp). Модели создаёт [`make_weapons.py`](tools/make_weapons.py): `python tools/make_weapons.py game/Weapons`. Меню открывают Esc и F10, клавиша 1 теперь занята мечом.
