// UI texts: X(id, English, Russian, Montenegrin (Latin script)). Included by i18n.h
// and i18n.c with X defined. A text with plural forms separates them with '|':
// English one|other, Russian and Montenegrin one|few|many (see i18n_plural). Every
// language must use the same printf conversions in the same order (host-tested).
// No include guard: meant to be included more than once.

// ---- practice modes (tiles, chips) and their status-bar names
X(S_MODE_FREE, "Free play", "Играй сам", "Slobodno")
X(S_MODE_FOLLOW, "Follow", "По нотам", "Po notama")
X(S_MODE_TRAIN, "Train", "Тренировка", "Vježba")
X(S_MODE_GAME, "Game", "Игра", "Igra")
X(S_MODE_FREE_CAPS, "FREE PLAY", "ИГРАЙ САМ", "SLOBODNO")
X(S_MODE_FOLLOW_CAPS, "FOLLOW", "ПО НОТАМ", "PO NOTAMA")
X(S_MODE_TRAIN_CAPS, "TRAIN", "ТРЕНИРОВКА", "VJEŽBA")
X(S_MODE_GAME_CAPS, "GAME", "ИГРА", "IGRA")
X(S_MODE_FREE_SUB, "Play anything", "Что хочешь", "Šta hoćeš")
X(S_MODE_FOLLOW_SUB, "Read the notes", "Читай ноты", "Čitaj note")
X(S_MODE_TRAIN_SUB, "Hold it right", "Держи верно", "Drži tačno")
X(S_MODE_GAME_SUB, "Catch notes!", "Лови ноты!", "Hvataj note!")
X(S_MODE_BEETLES, "Beetles", "Жучки", "Bubice")
X(S_MODE_BEETLES_CAPS, "BEETLES", "ЖУЧКИ", "BUBICE")
X(S_MODE_BEETLES_SUB, "Find the key", "Найди клавишу", "Nađi tipku")

// ---- beetles
X(S_BT_LEVEL, "Level %d", "Уровень %d", "Nivo %d")
X(S_BT_LEVEL_NAMES, "C D E F G|C to C|Find by name|C to G|Ledger lines|Bass clef|Bass, ledger lines|Both clefs|"
  "Sharps and flats|Everything|Note lengths|Lengths and eighths|All lengths, both clefs",
  "До Ре Ми Фа Соль|От До до До|Найди по имени|От До до Соль|Добавочные линейки|Басовый ключ|Бас, добавочные|"
  "Оба ключа|Диезы и бемоли|Всё вместе|Длительности|Длительности и восьмые|Все длительности, оба ключа",
  "C D E F G|Od C do C|Nađi po imenu|Od C do G|Pomoćne linije|Bas ključ|Bas, pomoćne linije|Oba ključa|"
  "Povisilice i snizilice|Sve zajedno|Trajanje nota|Trajanje i osmine|Sva trajanja, oba ključa")
X(S_BT_CATCH, "Catch the beetle!", "Поймай жучка!", "Uhvati bubicu!")
X(S_BT_WHERE, "Where is %s?", "Где %s?", "Gdje je %s?")
X(S_BT_OCTAVE, "Right note, other octave", "Та нота, другая октава", "Prava nota, druga oktava")
X(S_BT_FIRST_TRY, "first try", "сразу", "odmah")
X(S_BT_PER_NOTE, "s a note", "с на ноту", "s po noti")
X(S_BT_PASS_HINT, "Next level: 90%% first try, 3 s a note", "Дальше: 90%% сразу, 3 с на ноту",
  "Dalje: 90%% odmah, 3 s po noti")
X(S_BT_NEXT_LEVEL, "Next level", "Дальше", "Sljedeći")
X(S_BT_LEVELS, "Levels", "Уровни", "Nivoi")
X(S_BT_TOO_SHORT, "too short!", "слишком коротко!", "prekratko!")
X(S_BT_LEVEL_SUBS, "treble clef, 5 notes|treble clef, an octave|see a name, find the key|treble clef, wider|"
  "notes above and below|bass clef|bass, ledger lines|treble and bass|the black keys|both clefs, sharps, flats|"
  "whole, half, quarter|and eighths|every length, both clefs",
  "скрипичный ключ, 5 нот|скрипичный ключ, октава|видишь имя, найди клавишу|скрипичный ключ, шире|"
  "ноты над и под станом|басовый ключ|бас, добавочные линейки|скрипичный и басовый|чёрные клавиши|"
  "оба ключа, диезы, бемоли|целая, половинная, четверть|и восьмые|все длительности, оба ключа",
  "violinski ključ, 5 nota|violinski ključ, oktava|vidiš ime, nađi tipku|violinski ključ, šire|"
  "note iznad i ispod linija|bas ključ|bas, pomoćne linije|violinski i bas ključ|crne tipke|"
  "oba ključa, povisilice, snizilice|cijela, polovina, četvrtina|i osmine|sva trajanja, oba ključa")
X(S_BT_N_CAUGHT, "%d of %d caught", "пройдено %d из %d", "%d od %d uhvaćeno")
X(S_BT_PLAY, "play", "играть", "igraj")
X(S_BT_NEW_LEVEL, "new level", "новый", "novi nivo")
X(S_BT_CAUGHT, "Caught!", "Пойман!", "Uhvaćena!")
X(S_BT_HERE_IS, "Here is %s!", "Вот %s!", "Evo %s!")
X(S_BT_WRONG, "Not this one. Find the glow!", "Не та. Ищи светящуюся!", "Nije ta. Traži onu što svijetli!")
X(S_BT_TRY_AGAIN, "Try again", "Попробуй ещё", "Pokušaj ponovo")
X(S_BT_LOWER, "Go lower", "Ниже", "Niže")
X(S_BT_HIGHER, "Go higher", "Выше", "Više")
X(S_BT_NEXT_BEETLE, "Next beetle...", "Следующий жучок...", "Sljedeća bubica...")
X(S_BT_FIND_ON, "Find %s on the piano", "Найди %s на пианино", "Nađi %s na klaviru")
X(S_BT_ON_LINE, "%s sits on line %d", "%s на %d-й линейке", "%s je na %d. liniji")
X(S_BT_IN_SPACE, "%s sits in space %d", "%s в %d-м промежутке", "%s je u %d. razmaku")
X(S_BT_BELOW, "%s sits below the staff", "%s под нотным станом", "%s je ispod linija")
X(S_BT_ABOVE, "%s sits above the staff", "%s над нотным станом", "%s je iznad linija")
X(S_BT_LEN_DESC, "Eighth: half a beat|Quarter: 1 beat|Half note: 2 beats|Dotted half: 3 beats|Whole note: 4 beats",
  "Восьмая: полдоли|Четверть: 1 доля|Половинная: 2 доли|Половинная с точкой: 3 доли|Целая: 4 доли",
  "Osmina: pola dobe|Četvrtina: 1 doba|Polovina: 2 dobe|Polovina s tačkom: 3 dobe|Cijela: 4 dobe")
X(S_BT_SUPER, "Super catch!", "Отличный улов!", "Super ulov!")
X(S_BT_NEARLY, "Nearly there!", "Почти!", "Skoro!")
X(S_BT_KEEP, "Keep catching!", "Лови ещё!", "Hvataj dalje!")
X(S_BT_OPEN, "Level %d open: %s", "Уровень %d открыт: %s", "Nivo %d otvoren: %s")
X(S_BT_NEED, "Need 90%% for level %d", "Нужно 90%% для уровня %d", "Treba 90%% za nivo %d")
X(S_BT_LEGEND, "first try|slow, over 3 s|needed help", "сразу|медленно, дольше 3 с|с подсказкой",
  "odmah|sporo, preko 3 s|uz pomoć")
X(S_BT_LENGTH, "length", "длина", "trajanje")
X(S_BT_RESUME, "Resume", "Продолжить", "Nastavi")

// ---- home
X(S_RUNS_SO_FAR, "%ld run so far|%ld runs so far", "%ld занятие|%ld занятия|%ld занятий",
  "%ld sviranje|%ld sviranja|%ld sviranja")
X(S_DAYS_THIS_WEEK, "%ld day this week|%ld days this week",
  "%ld день на неделе|%ld дня на неделе|%ld дней на неделе",
  "%ld dan ove sedmice|%ld dana ove sedmice|%ld dana ove sedmice")
X(S_WEEKDAYS, "M|T|W|T|F|S|S", "П|В|С|Ч|П|С|В", "P|U|S|Č|P|S|N")
X(S_HI_NAME, "Hi %s!", "Привет, %s!", "Zdravo, %s!")
X(S_HI, "Hi there!", "Привет!", "Zdravo!")
X(S_WHAT_TO_PLAY, "What shall we play?", "Что сыграем?", "Šta ćemo svirati?")
X(S_SONG_N_OF, "Song %d of %d", "Песня %d из %d", "Pjesma %d od %d")
X(S_BEST_PCT, "best %d%%", "рекорд %d%%", "rekord %d%%")
X(S_NEW, "new", "новая", "nova")
X(S_CANT_OPEN, "This song can't be opened", "Эту песню не открыть", "Ova pjesma se ne može otvoriti")
X(S_NOT_SAVED, "progress is not saved here", "прогресс здесь не сохраняется", "napredak se ovdje ne čuva")
X(S_CHOOSE_SONG, "Choose a song (%d)", "Выбери песню (%d)", "Izaberi pjesmu (%d)")

// ---- songs
X(S_SONGS, "Songs", "Песни", "Pjesme")
X(S_BOTH_HANDS, "both hands", "две руки", "obje ruke")
X(S_RIGHT_HAND, "right hand", "правая рука", "desna ruka")
X(S_LEFT_HAND, "left hand", "левая рука", "lijeva ruka")
X(S_UPLOADED, "uploaded", "загружена", "dodata")
X(S_HOW_TO_PLAY, "How shall we play it?", "Как будем играть?", "Kako ćemo svirati?")
X(S_FOR_MODE, "for %s", "для: %s", "za: %s")
X(S_ADD_SONGS_COLON, "Add songs:", "Добавить:", "Dodaj:")
X(S_WIFI_OFF, "Wi-Fi off", "Wi-Fi выкл.", "Wi-Fi isklj.")
X(S_N_SONGS, "%ld song|%ld songs", "%ld песня|%ld песни|%ld песен", "%ld pjesma|%ld pjesme|%ld pjesama")

// ---- add songs
X(S_ADD_SONGS, "Add songs", "Добавить песни", "Dodaj pjesme")
X(S_NO_WIFI_SET, "no Wi-Fi set", "Wi-Fi не задан", "Wi-Fi nije podešen")
X(S_WIFI_IS_OFF, "Wi-Fi\nis off", "Wi-Fi\nвыключен", "Wi-Fi\nisključen")
X(S_SAME_WIFI, "Same Wi-Fi as Pytanyano", "Та же сеть Wi-Fi", "Ista Wi-Fi mreža")
X(S_SET_IN_SETTINGS, "set it in Settings", "задай в Настройках", "podesi u Podešavanjima")
X(S_SCAN_OR_OPEN, "Scan, or open", "Сканируй или открой", "Skeniraj ili otvori")
X(S_DROP_FILES, "Drop .abc or .mid files", "Перетащи .abc или .mid", "Prevuci .abc ili .mid")
X(S_SHOW_UP_IN_SONGS, "they show up in Songs", "они появятся в Песнях", "pojaviće se u Pjesmama")
X(S_N_SONGS_ON_DEVICE, "%ld song on device|%ld songs on device",
  "%ld песня в памяти|%ld песни в памяти|%ld песен в памяти",
  "%ld pjesma u memoriji|%ld pjesme u memoriji|%ld pjesama u memoriji")
X(S_MB_FREE, "%.1f MB free", "свободно %.1f МБ", "slobodno %.1f MB")
X(S_NO_STORAGE, "no storage: built-in songs only", "нет памяти: только встроенные", "nema memorije: samo ugrađene")
X(S_BACK_TO_SONGS, "Back to songs", "К песням", "Nazad na pjesme")

// ---- no keyboard
X(S_NOT_A_KEYBOARD, "That is not a keyboard", "Это не клавиатура", "To nije klavijatura")
X(S_PLUG_IN_KEYBOARD, "Plug in the keyboard", "Подключи клавиатуру", "Priključi klavijaturu")
X(S_USB_INTO_PORT, "USB cable into the  %s  port", "USB-кабель в разъём  %s", "USB kabl u priključak  %s")
X(S_SWITCH_KEYBOARD_ON, "switch the keyboard on", "включи клавиатуру", "uključi klavijaturu")
X(S_LOOKING_FOR_KEYS, "looking for keys...", "ищу клавиатуру...", "tražim klavijaturu...")
X(S_GO_ON_WITHOUT, "Go on without keys", "Без клавиатуры", "Bez klavijature")
X(S_UNPLUG_OTHER, "unplug what is in the port", "вынь то, что в разъёме", "izvadi ono što je u priključku")
X(S_NO_KEYS, "no keys", "нет клавиш", "nema tipki")

// ---- volume pop-up
X(S_KNOB, "knob", "ручка", "točkić")
X(S_SLIDER, "slider", "ползунок", "klizač")

// ---- playing
X(S_PLAY, "play", "играй", "sviraj")
X(S_KEEP_HOLDING, "keep holding...", "держи...", "drži...")
X(S_LET_GO, "let go!", "отпускай!", "pusti!")
X(S_TOO_LONG, "too long!", "слишком долго!", "predugo!")
X(S_FB_MISS, "Miss", "Мимо", "Promašaj")
X(S_FB_GREAT, "Great!", "Отлично!", "Odlično!")
X(S_FB_GOOD, "Good", "Хорошо", "Dobro")
X(S_FB_OK, "OK", "Неплохо", "Može")
X(S_LAST_LIFE, "Last life!", "Последняя жизнь!", "Posljednji život!")
X(S_FASTER, "Faster! Tempo %d%%", "Быстрее! Темп %d%%", "Brže! Tempo %d%%")
X(S_HINTS_ON, "key hints on", "подсказки вкл.", "pomoć uklj.")
X(S_HINTS_OFF, "key hints off", "подсказки выкл.", "pomoć isklj.")
X(S_PLAYING_TIME, "playing time", "время игры", "vrijeme sviranja")
X(S_NOTES, "notes", "нот", "nota")
X(S_NOTES_PER_MIN, "notes / min", "нот в мин.", "nota / min")
X(S_SOFT_LOUD, "soft - loud", "тихо - громко", "tiho - glasno")
X(S_LAST_NOTES, "last notes", "последние ноты", "posljednje note")
X(S_STOP_PAUSE, "Stop: pause", "Стоп: пауза", "Stop: pauza")
X(S_GET_READY, "Get ready!", "Приготовься!", "Spremi se!")
X(S_FIRST_NOTE, "first note", "первая нота", "prva nota")
X(S_COUNTIN_INFO, "%d/%d  -  tempo %d", "%d/%d  -  темп %d", "%d/%d  -  tempo %d")
X(S_PAUSED, "Paused", "Пауза", "Pauza")
X(S_GO_ON, "Go on", "Дальше", "Nastavi")
X(S_FINISH, "Finish", "Закончить", "Završi")
X(S_RESTART, "Restart", "Сначала", "Ispočetka")
X(S_KBD_AWAY, "The keyboard is unplugged", "Клавиатура отключена", "Klavijatura nije priključena")
X(S_LEFT_AUTO, "left hand: auto", "левая рука: сама", "lijeva ruka: sama")
X(S_RIGHT_AUTO, "right hand: auto", "правая рука: сама", "desna ruka: sama")
X(S_SOUND_N_OF, "sound %d of %d", "звук %d из %d", "zvuk %d od %d")
X(S_VOICES, "voices %d", "голоса %d", "glasovi %d")
X(S_PEDAL, "pedal", "педаль", "pedala")
X(S_COUNTIN_BARS, "count-in  -  %ld bar|count-in  -  %ld bars", "отсчёт  -  %ld такт|отсчёт  -  %ld такта|отсчёт  -  %ld тактов",
  "odbrojavanje  -  %ld takt|odbrojavanje  -  %ld takta|odbrojavanje  -  %ld taktova")
X(S_HITS_N, "hits %lu", "попал %lu", "pogoci %lu")
X(S_MISSED_N, "missed %lu", "мимо %lu", "greške %lu")
X(S_STREAK_N, "streak %lu", "серия %lu", "niz %lu")
X(S_SHORT_N, "short %lu", "коротко %lu", "kratko %lu")
X(S_RIGHT_N, "right %lu", "верно %lu", "tačno %lu")
X(S_LONG_N, "long %lu", "долго %lu", "dugo %lu")
X(S_BAR_N, "bar %lu/%lu", "такт %lu/%lu", "takt %lu/%lu")

// ---- summary
X(S_STOPPED, "stopped", "остановлено", "zaustavljeno")
X(S_DONE, "done", "готово", "gotovo")
X(S_PER_MIN, "per min", "в минуту", "u minuti")
X(S_RIGHT_NOTES, "right notes", "верных нот", "tačnih nota")
X(S_CHEER_PLAYED, "Well played", "Хорошо сыграно", "Dobro odsvirano")
X(S_CHEER_EXCELLENT, "Excellent", "Превосходно", "Odlično")
X(S_CHEER_SUPER, "Super", "Супер", "Super")
X(S_CHEER_WELL_DONE, "Well done", "Молодец", "Bravo")
X(S_CHEER_NICE_TRY, "Nice try", "Хорошая попытка", "Dobar pokušaj")
X(S_CHEER_KEEP_GOING, "Keep going", "Продолжай", "Samo naprijed")
X(S_FIRST_TIME, "first time on this song", "первый раз с этой песней", "prvi put ova pjesma")
X(S_YOUR_BEST, "your best on this song", "твой рекорд в этой песне", "tvoj rekord u ovoj pjesmi")
X(S_BEST_SO_FAR, "best so far: %d%%", "рекорд: %d%%", "rekord: %d%%")
X(S_LAST_RUNS, "last %ld run|last %ld runs", "последних: %ld|последних: %ld|последних: %ld",
  "posljednjih: %ld|posljednjih: %ld|posljednjih: %ld")
X(S_SCORE, "score", "очки", "bodovi")
X(S_NEW_RECORD, "New record: %lu", "Новый рекорд: %lu", "Novi rekord: %lu")
X(S_RECORD_BY, "record %lu: %s", "рекорд %lu: %s", "rekord %lu: %s")
X(S_RECORD, "record %lu", "рекорд %lu", "rekord %lu")
X(S_SOUND, "sound", "звук", "zvuk")
X(S_EARLY, "early", "рано", "rano")
X(S_ON_TIME, "on time", "вовремя", "na vrijeme")
X(S_LATE, "late", "поздно", "kasno")
X(S_SHORT, "short", "коротко", "kratko")
X(S_OK, "ok", "верно", "dobro")
X(S_LONG, "long", "долго", "dugo")
X(S_TIMING, "timing", "ритм", "ritam")
X(S_NOTE_LENGTH, "note length", "длина", "dužina")
X(S_IT_WAITED, "it waited for you", "ждали тебя", "čekalo te je")
X(S_OF_N, "of %d", "из %d", "od %d")
X(S_BEST_STREAK, "best streak", "макс. серия", "maks. niz")
X(S_AGAIN, "Again", "Ещё раз", "Ponovo")
X(S_NEXT_SONG, "Next song", "Дальше", "Sljedeća")

// ---- settings
X(S_SETTINGS, "Settings", "Настройки", "Podešavanja")
X(S_TEMPO, "Tempo", "Темп", "Tempo")
X(S_HANDS, "Hands", "Руки", "Ruke")
X(S_WAIT_FOR_NOTES, "Wait for notes", "Ждать ноту", "Čekaj notu")
X(S_NOTES_AS, "Notes as", "Ноты как", "Note kao")
X(S_COUNT_IN, "Count-in", "Отсчёт", "Odbrojavanje")
X(S_OTHER_HAND, "Other hand plays along", "Вторая рука играет сама", "Druga ruka svira sama")
X(S_KEY_HINTS, "Key hints", "Подсказки", "Pomoć: tipke")
X(S_SOUND_ROW, "Sound", "Звук", "Zvuk")
X(S_WIFI, "Wi-Fi", "Wi-Fi", "Wi-Fi")
X(S_TOUCH_SCREEN, "Touch screen", "Сенсорный экран", "Ekran na dodir")
X(S_LANGUAGE, "Language", "Язык", "Jezik")
X(S_GAME_LEVEL, "Game level", "Уровень", "Nivo igre")
X(S_GAME_SOUNDS, "Game sounds", "Звуки игры", "Zvukovi igre")
X(S_SPEED_UP, "Game speeds up", "Игра ускоряется", "Igra se ubrzava")
X(S_SEG_EASY, "Easy", "Легко", "Lako")
X(S_SEG_NORMAL, "Normal", "Норма", "Srednje")
X(S_SEG_HARD, "Hard", "Трудно", "Teško")
X(S_NOTE_NAMES, "Note names", "Названия нот", "Imena nota")
X(S_SEG_LEFT, "Left", "Левая", "Lijeva")
X(S_SEG_BOTH, "Both", "Обе", "Obje")
X(S_SEG_RIGHT, "Right", "Правая", "Desna")
X(S_SEG_AUTO, "Auto", "Авто", "Auto")
X(S_SEG_SCORE, "Score", "Ноты", "Note")
X(S_SEG_ROLL, "Roll", "Полосы", "Trake")
X(S_SEG_LETTERS, "C D E", "C D E", "C D E")
X(S_SEG_SOLFEGE, "Do Re Mi", "До Ре Ми", "Do Re Mi")
X(S_CONNECTING, "connecting", "подключение", "povezivanje")
X(S_OFF_POWER, "off (weak power)", "выкл. (слабое питание)", "isklj. (slabo napajanje)")
X(S_SET_NOT_RUNNING, "set, not running", "задан, не работает", "podešen, ne radi")
X(S_NOT_SET, "not set", "не задан", "nije podešen")
X(S_CALIBRATE, "calibrate", "калибровка", "kalibracija")
X(S_NOT_CALIBRATED, "not calibrated", "не настроен", "nije podešen")
X(S_WIFI_NETWORK, "Network: %s", "Сеть: %s", "Mreža: %s")
X(S_WIFI_CONNECTED, "Connected, %s", "Подключено, %s", "Povezano, %s")
X(S_WIFI_SIGNAL, "Signal: weak|Signal: fair|Signal: strong", "Сигнал: слабый|Сигнал: средний|Сигнал: сильный",
  "Signal: slab|Signal: srednji|Signal: jak")
X(S_WIFI_TRYING, "Connecting, attempt %d", "Подключение, попытка %d", "Povezivanje, pokušaj %d")
X(S_WIFI_NOT_FOUND, "Network not found (2.4 GHz only)", "Сеть не найдена (только 2,4 ГГц)",
  "Mreža nije nađena (samo 2,4 GHz)")
X(S_WIFI_BAD_PASS, "Wrong password?", "Неверный пароль?", "Pogrešna lozinka?")
X(S_WIFI_FAIL_CODE, "Can't connect (code %d)", "Не подключается (код %d)", "Ne povezuje se (kod %d)")
X(S_WIFI_SETTINGS, "Wi-Fi settings", "Настройки Wi-Fi", "Podešavanja Wi-Fi")
X(S_CLOSE, "Close", "Закрыть", "Zatvori")
X(S_USE_WIFI, "Use Wi-Fi", "Включить Wi-Fi", "Koristi Wi-Fi")
X(S_WIFI_DISABLED, "off", "выключен", "isključen")
X(S_TURN_ON, "Turn on", "Включить", "Uključi")
X(S_WIFI_AUTO_OFF, "Its start restarted the board", "Его запуск перезагружал плату", "Njegov start je restartovao ploču")
X(S_TRY_AGAIN_BTN, "Try again", "Попробовать", "Pokušaj")
X(S_WIFI_DIPPED, "Its start dipped the power last time", "В прошлый раз просело питание", "Prošli put je palo napajanje")
X(S_WIFI_NAME, "Wi-Fi name (2.4 GHz)", "Имя Wi-Fi (2,4 ГГц)", "Ime Wi-Fi mreže (2,4 GHz)")
X(S_PASSWORD, "password", "пароль", "lozinka")
X(S_SAVE_RESTART, "Save + restart", "Сохр. + рестарт", "Sačuvaj + restart")
X(S_CANCEL, "Cancel", "Отмена", "Otkaži")

// ---- name entry
X(S_YOUR_NAME, "Your name", "Твоё имя", "Tvoje ime")
X(S_SIGN_RECORD, "New record! Who played?", "Новый рекорд! Кто играл?", "Novi rekord! Ko je svirao?")
X(S_NAME_HINT, "white keys are letters", "белые клавиши - буквы", "bijele tipke su slova")
X(S_NAME_DONE_HINT, "center button: done   back: skip", "центр. кнопка: готово   назад: пропуск",
  "srednje dugme: gotovo   nazad: preskoči")
X(S_OCT_BEYOND, "%s is beyond the keyboard's keys", "%s — за краем клавиатуры", "%s je van tipki klavijature")
X(S_PRESS_LEFTMOST, "To start: the leftmost white key", "Начни: самая левая белая клавиша",
  "Za početak: krajnja lijeva bijela tipka")
X(S_OCT_HIGHER, "%s is %ld octave higher: hand to the right|%s is %ld octaves higher: hand to the right",
  "%s на %ld октаву выше: руку правее|%s на %ld октавы выше: руку правее|%s на %ld октав выше: руку правее",
  "%s je %ld oktavu više: ruku desno|%s je %ld oktave više: ruku desno|%s je %ld oktava više: ruku desno")
X(S_OCT_LOWER, "%s is %ld octave lower: hand to the left|%s is %ld octaves lower: hand to the left",
  "%s на %ld октаву ниже: руку левее|%s на %ld октавы ниже: руку левее|%s на %ld октав ниже: руку левее",
  "%s je %ld oktavu niže: ruku lijevo|%s je %ld oktave niže: ruku lijevo|%s je %ld oktava niže: ruku lijevo")
X(S_OCTAVE_OFF, "Out of range: press OCTAVE + and - together", "Вне диапазона: нажми OCTAVE + и - вместе",
  "Van opsega: pritisni OCTAVE + i - zajedno")
X(S_PLAYER_NAME, "Player name", "Имя игрока", "Ime igrača")
X(S_NOBODY, "not set", "не задано", "nije postavljeno")

// ---- touch calibration
X(S_TAP_CROSS, "Tap the centre of the cross", "Нажми в центр крестика", "Dodirni centar krstića")
X(S_FINGERNAIL, "a fingernail or a stylus works best", "лучше ногтем или стилусом", "najbolje noktom ili olovkom")
X(S_TAPS_OFF, "Those taps didn't line up - again", "Не совпало - ещё раз", "Nije se poklopilo - ponovo")
X(S_TRY_IT, "Try it: the dot follows your finger", "Проверь: точка идёт за пальцем", "Probaj: tačka prati prst")
X(S_THEN_SAVE, "then tap Save", "потом нажми Сохранить", "pa dodirni Sačuvaj")
X(S_ANY_KEY_CANCELS, "any keyboard button: cancel", "любая кнопка клавиатуры: отмена", "bilo koje dugme: otkaži")
X(S_SAVE, "Save", "Сохранить", "Sačuvaj")
X(S_REDO, "Redo", "Заново", "Ponovo")

// ---- sounds (synth patches, in synth.c order)
X(S_PATCH_GRAND, "Grand Piano", "Рояль", "Klavir")
X(S_PATCH_FM_PIANO, "FM Piano", "FM-пианино", "FM klavir")
X(S_PATCH_ORGAN, "Organ", "Орган", "Orgulje")
X(S_PATCH_BELLS, "Bells", "Колокола", "Zvona")
X(S_PATCH_FLUTE, "Flute", "Флейта", "Flauta")
X(S_PATCH_CHIP, "Chip", "8-бит", "8-bit")
X(S_PATCH_STRINGS, "Strings", "Струнные", "Gudači")
