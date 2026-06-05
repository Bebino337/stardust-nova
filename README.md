# STARDUST NOVA — PS Vita Space Shooter

## О игре
Красивый аркадный шутер для PS Vita. Отбивайся от волн врагов,
зарабатывай очки и выживай как можно дольше!

---

## Управление
| Кнопка            | Действие                        |
|-------------------|---------------------------------|
| Левый стик / D-Pad | Движение корабля               |
| × (Cross)         | Выстрел (быстрый лазер)        |
| ■ (Square)        | Ракеты (широкий залп)          |
| R-Trigger         | Щит (держи — активен щит)      |
| Start             | Пауза / Возобновить            |
| Select            | Выход в LiveArea               |

---

## Как собрать VPK

### Требования
- [VitaSDK](https://vitasdk.org/) установлен и прописан в `$VITASDK`
- `cmake`, `make`, `zip`

### Сборка
```bash
export VITASDK=/usr/local/vitasdk   # путь к твоему VitaSDK
cd STARDUST_NOVA
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make
```
После успешной сборки в папке `build/` появится `StardustNova.vpk`.

### Установка на PS Vita
1. Включи **VitaShell** на приставке.
2. Скопируй `StardustNova.vpk` через USB / FTP / SD-карту.
3. В VitaShell перейди к файлу → нажми × → **Install**.
4. Запускай из LiveArea!

---

## Структура проекта
```
STARDUST_NOVA/
├── main.c                          ← весь исходный код игры
├── CMakeLists.txt                  ← система сборки
├── sce_sys/
│   ├── param.sfo                   ← метаданные приложения
│   ├── icon0.png                   ← иконка 128×128
│   └── livearea/contents/
│       ├── template.xml
│       ├── bg.png                  ← фон LiveArea 280×158
│       └── startup.png             ← заставка 280×158
└── README.md
```

---

## Геймплей
- Враги приходят **волнами** — каждая волна больше и быстрее.
- **3 типа врагов**: Fighter (1 HP), Heavy (3 HP), Scout.
- Щит защищает от столкновений, но тратит энергию.
- Если враг вылетает за нижний край — теряешь жизнь.
- Бонус 500×wave очков за зачистку волны.

Удачи, пилот! 🚀
