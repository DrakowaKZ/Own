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
