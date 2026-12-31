// Noire Arcade - a collection of small games for the Noire's Mod app shell.
// All UI is built with the existing ui/api app framework.

function NoireArcade_Label(id, eid, x, y, w, h, text, scale, textColor) {
    var element = ui.button(id, eid, x, y, w, h, text, UI.BOLD, color.empty, scale || 0.78);
    api.element(id, element, "colorText", textColor || color.white);
    api.element(id, element, "hoverStyle", 0);
    return element;
}

function NoireArcade_Button(id, eid, x, y, w, h, text, background, scale) {
    var element = ui.button(id, eid, x, y, w, h, text, UI.CENTER | UI.BOLD, background || color.windowItem, scale || 0.82);
    api.element(id, element, "colorText", color.white);
    return element;
}

function NoireArcade_Init(appID) {
    var id = ui.window(-1, app.list[appID].nameid, app.list[appID].name, app.list[appID].icon, 0, 900, 680, color.white, color.windowHeader, color.window);
    if (!ctx[id]) ctx[id] = {};

    ctx[id].self = id;
    ctx[id].mode = "menu";
    ctx[id].close = ui.windowButton(id, -1, 0, "✕", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].close, NoireArcade_Exit);
    ctx[id].minimize = ui.windowButton(id, -1, 1, "−", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].minimize, NoireArcade_Minimize);
    ctx[id].pin = ui.windowButton(id, -1, 2, "⚲", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].pin, NoireArcade_Pin);
    ctx[id].link = ui.windowButton(id, -1, 3, "⌖", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].link, NoireArcade_Link);
    ctx[id].keyboard = ui.windowButton(id, -1, 4, "⌨", UI.BOLD, color.windowButton, 1.00);
    ui.func(id, ctx[id].keyboard, NoireArcade_Keyboard);

    // Keyboard games work immediately after opening the app.
    api.window(id, "keyboardCapture", true);
    NoireArcade_DrawMenu(id);
}

function NoireArcade_DrawMenu(id) {
    ui.clearWindow(id, 50, 400);
    ctx[id].mode = "menu";
    api.window(id, "name", "Noire Arcade — мини-игры");

    ui.button(id, 50, 22, 18, 856, 82, "", 0, color.windowSide, 1.00);
    NoireArcade_Label(id, 51, 42, 27, 420, 38, "NOIRE ARCADE", 1.32, color.accent3);
    NoireArcade_Label(id, 52, 44, 61, 760, 24, "Выбирай игру. Никаких установок и лишней возни.", 0.78, color.grey);

    var cards = [
        { title: "🐍  ЗМЕЙКА", desc: "Собирай яблоки, не врезайся в себя.", id: 60, accent: 120, titleID: 130, descID: 140, x: 28, y: 128, tint: color.green3 },
        { title: "🔢  2048", desc: "Сдвигай плитки и собирай число 2048.", id: 61, accent: 121, titleID: 131, descID: 141, x: 458, y: 128, tint: color.accent3 },
        { title: "❌  КРЕСТИКИ-НОЛИКИ", desc: "Сыграй против компьютера. Он не поддаётся.", id: 62, accent: 122, titleID: 132, descID: 142, x: 28, y: 252, tint: color.purple3 },
        { title: "💣  САПЁР", desc: "Открывай клетки и обходи мины.", id: 63, accent: 123, titleID: 133, descID: 143, x: 458, y: 252, tint: color.orange3 },
        { title: "🧠  ПАМЯТЬ", desc: "Открывай карточки и находи одинаковые пары.", id: 64, accent: 124, titleID: 134, descID: 144, x: 28, y: 376, tint: color.blue3 }
    ];

    for (var i = 0; i < cards.length; i++) {
        var c = cards[i];
        ui.button(id, c.id, c.x, c.y, 410, 94, "", 0, color.windowHeader, 1.00);
        ui.button(id, c.accent, c.x, c.y, 6, 94, "", 0, c.tint, 1.00);
        NoireArcade_Label(id, c.titleID, c.x + 20, c.y + 13, 374, 30, c.title, 0.94, color.white);
        NoireArcade_Label(id, c.descID, c.x + 20, c.y + 48, 374, 25, c.desc, 0.70, color.grey);
    }

    NoireArcade_Label(id, 82, 458, 401, 410, 26, "Выбери карточку слева, чтобы начать →", 0.72, color.grey);
    ui.button(id, 185, 22, 530, 856, 1, "", 0, color.windowSide, 1.00);
    NoireArcade_Label(id, 186, 28, 548, 850, 32, "Управление: WASD / стрелки — движение · мышь — выбор · ESC — в меню игры", 0.70, color.grey);
    NoireArcade_Label(id, 187, 28, 610, 840, 26, "5 игр  •  локально  •  без аккаунта  •  запускаются прямо в окне приложения", 0.66, color.grey);
}

function NoireArcade_DrawGameHeader(id, title, hint) {
    ui.button(id, 50, 22, 16, 856, 76, "", 0, color.windowSide, 1.00);
    NoireArcade_Button(id, 51, 36, 34, 112, 38, "←  МЕНЮ", color.windowHeader, 0.72);
    NoireArcade_Button(id, 52, 758, 34, 104, 38, "ЗАНОВО", color.windowHeader, 0.72);
    NoireArcade_Label(id, 53, 170, 24, 560, 34, title, 1.02, color.accent3);
    NoireArcade_Label(id, 54, 170, 58, 560, 24, hint, 0.68, color.grey);
}

function NoireArcade_DrawSideInfo(id, title, line1, line2, line3) {
    ui.button(id, 300, 555, 130, 300, 310, "", 0, color.windowSide, 1.00);
    NoireArcade_Label(id, 301, 577, 150, 256, 32, title, 0.90, color.accent3);
    NoireArcade_Label(id, 302, 578, 202, 250, 32, line1 || "", 0.82, color.white);
    NoireArcade_Label(id, 303, 578, 246, 250, 32, line2 || "", 0.72, color.grey);
    NoireArcade_Label(id, 304, 578, 292, 250, 72, line3 || "", 0.66, color.grey);
}

function NoireArcade_SetMode(id, mode) {
    ctx[id].mode = mode;
    if (mode === "snake") NoireArcade_SnakeInit(id);
    else if (mode === "2048") NoireArcade_2048Init(id);
    else if (mode === "ttt") NoireArcade_TTTInit(id);
    else if (mode === "mines") NoireArcade_MinesInit(id);
    else if (mode === "memory") NoireArcade_MemoryInit(id);
}

function NoireArcade_Restart(id) {
    NoireArcade_SetMode(id, ctx[id].mode);
}

// -----------------------------------------------------------------------------
// Snake
// -----------------------------------------------------------------------------

function NoireArcade_SnakeInit(id) {
    var c = ctx[id];
    c.snake = [{ x: 7, y: 6 }, { x: 6, y: 6 }, { x: 5, y: 6 }];
    c.snakeDir = { x: 1, y: 0 };
    c.snakeNextDir = { x: 1, y: 0 };
    c.snakeScore = 0;
    c.snakeOver = false;
    c.snakeTick = Date.now();
    c.snakeSpeed = 145;
    NoireArcade_SnakeSpawnApple(id);
    NoireArcade_DrawSnake(id);
}

function NoireArcade_SnakeSpawnApple(id) {
    var c = ctx[id];
    var valid = false;
    var tries = 0;
    while (!valid && tries < 500) {
        c.snakeApple = { x: Math.floor(Math.random() * 15), y: Math.floor(Math.random() * 12) };
        valid = true;
        for (var i = 0; i < c.snake.length; i++) {
            if (c.snake[i].x === c.snakeApple.x && c.snake[i].y === c.snakeApple.y) valid = false;
        }
        tries++;
    }
}

function NoireArcade_DrawSnake(id) {
    var c = ctx[id];
    ui.clearWindow(id, 50, 400);
    NoireArcade_DrawGameHeader(id, "ЗМЕЙКА", "Стрелки или WASD. Не разворачивайся прямо в своё тело.");
    ui.button(id, 90, 28, 120, 470, 390, "", 0, color.dark4, 1.00);
    for (var y = 0; y < 12; y++) {
        for (var x = 0; x < 15; x++) {
            var text = "";
            var bg = color.dark3;
            if (c.snakeApple && c.snakeApple.x === x && c.snakeApple.y === y) {
                text = "◆";
                bg = color.red3;
            }
            for (var i = 0; i < c.snake.length; i++) {
                if (c.snake[i].x === x && c.snake[i].y === y) {
                    text = i === 0 ? "●" : "▪";
                    bg = i === 0 ? color.accent3 : color.green3;
                    break;
                }
            }
            if (c.snakeOver && c.snakeApple && c.snakeApple.x === x && c.snakeApple.y === y) bg = color.red3;
            ui.button(id, 100 + y * 15 + x, 36 + x * 29, 128 + y * 29, 26, 26, text, UI.CENTER | UI.BOLD, bg, 0.72);
        }
    }
    NoireArcade_DrawSideInfo(id, "ТВОЙ РЕЗУЛЬТАТ", "Очки: " + c.snakeScore, "Длина: " + c.snake.length, c.snakeOver ? "ИГРА ОКОНЧЕНА\nНажми «ЗАНОВО»." : "Собирай ◆ и расти.\nESC — вернуться в меню.");
    if (c.snakeOver) NoireArcade_Label(id, 305, 580, 375, 245, 42, "СТОЛКНОВЕНИЕ!", 0.88, color.red3);
}

function NoireArcade_SnakeTick(id, now) {
    var c = ctx[id];
    if (c.mode !== "snake" || c.snakeOver || now - c.snakeTick < c.snakeSpeed) return;
    c.snakeTick = now;
    c.snakeDir = { x: c.snakeNextDir.x, y: c.snakeNextDir.y };
    var head = c.snake[0];
    var next = { x: head.x + c.snakeDir.x, y: head.y + c.snakeDir.y };
    var grow = c.snakeApple && next.x === c.snakeApple.x && next.y === c.snakeApple.y;
    if (next.x < 0 || next.x >= 15 || next.y < 0 || next.y >= 12) {
        c.snakeOver = true;
        NoireArcade_DrawSnake(id);
        return;
    }
    var bodyLimit = grow ? c.snake.length : c.snake.length - 1;
    for (var i = 0; i < bodyLimit; i++) {
        if (c.snake[i].x === next.x && c.snake[i].y === next.y) {
            c.snakeOver = true;
            NoireArcade_DrawSnake(id);
            return;
        }
    }
    c.snake.unshift(next);
    if (grow) {
        c.snakeScore += 10;
        NoireArcade_SnakeSpawnApple(id);
    } else c.snake.pop();
    NoireArcade_DrawSnake(id);
}

// -----------------------------------------------------------------------------
// 2048
// -----------------------------------------------------------------------------

function NoireArcade_2048Init(id) {
    var c = ctx[id];
    c.grid2048 = [];
    for (var i = 0; i < 16; i++) c.grid2048[i] = 0;
    c.score2048 = 0;
    c.over2048 = false;
    NoireArcade_2048Spawn(id);
    NoireArcade_2048Spawn(id);
    NoireArcade_Draw2048(id);
}

function NoireArcade_2048Spawn(id) {
    var c = ctx[id];
    var empty = [];
    for (var i = 0; i < 16; i++) if (c.grid2048[i] === 0) empty.push(i);
    if (empty.length === 0) return;
    var cell = empty[Math.floor(Math.random() * empty.length)];
    c.grid2048[cell] = Math.random() < 0.9 ? 2 : 4;
}

function NoireArcade_2048Move(id, direction) {
    var c = ctx[id];
    if (c.over2048) return;
    var changed = false;
    for (var line = 0; line < 4; line++) {
        var coords = [];
        for (var p = 0; p < 4; p++) {
            var x = 0, y = 0;
            if (direction === "left") { x = p; y = line; }
            if (direction === "right") { x = 3 - p; y = line; }
            if (direction === "up") { x = line; y = p; }
            if (direction === "down") { x = line; y = 3 - p; }
            coords.push(y * 4 + x);
        }
        var values = [];
        for (var k = 0; k < 4; k++) if (c.grid2048[coords[k]] !== 0) values.push(c.grid2048[coords[k]]);
        var merged = [];
        for (var v = 0; v < values.length; v++) {
            if (v + 1 < values.length && values[v] === values[v + 1]) {
                merged.push(values[v] * 2);
                c.score2048 += values[v] * 2;
                v++;
            } else merged.push(values[v]);
        }
        for (var w = 0; w < 4; w++) {
            var value = w < merged.length ? merged[w] : 0;
            if (c.grid2048[coords[w]] !== value) changed = true;
            c.grid2048[coords[w]] = value;
        }
    }
    if (changed) NoireArcade_2048Spawn(id);
    var canMove = false;
    for (var i = 0; i < 16; i++) {
        if (c.grid2048[i] === 0) canMove = true;
        if (i % 4 !== 3 && c.grid2048[i] === c.grid2048[i + 1]) canMove = true;
        if (i < 12 && c.grid2048[i] === c.grid2048[i + 4]) canMove = true;
    }
    c.over2048 = !canMove;
    if (changed || c.over2048) NoireArcade_Draw2048(id);
}

function NoireArcade_Draw2048(id) {
    var c = ctx[id];
    ui.clearWindow(id, 50, 400);
    NoireArcade_DrawGameHeader(id, "2048", "Стрелки или WASD — сдвиг плиток. Одинаковые числа объединяются.");
    ui.button(id, 90, 92, 126, 390, 390, "", 0, color.dark4, 1.00);
    for (var i = 0; i < 16; i++) {
        var value = c.grid2048[i];
        var bg = color.windowHeader;
        if (value === 2) bg = color.blue5;
        else if (value === 4) bg = color.blue3;
        else if (value === 8) bg = color.green3;
        else if (value === 16) bg = color.green5;
        else if (value === 32) bg = color.orange3;
        else if (value === 64) bg = color.orange5;
        else if (value >= 128 && value < 512) bg = color.red3;
        else if (value >= 512) bg = color.purple3;
        ui.button(id, 100 + i, 102 + (i % 4) * 94, 136 + Math.floor(i / 4) * 94, 84, 84, value === 0 ? "" : String(value), UI.CENTER | UI.BOLD, bg, value >= 1024 ? 0.82 : 1.00);
    }
    NoireArcade_DrawSideInfo(id, "2048", "Очки: " + c.score2048, "Цель: 2048", c.over2048 ? "ХОДОВ БОЛЬШЕ НЕТ.\nНачни заново." : "Собирай большие числа.\nНе забивай поле.");
    if (c.over2048) NoireArcade_Label(id, 305, 580, 375, 245, 42, "НЕТ ХОДОВ", 0.88, color.red3);
}

// -----------------------------------------------------------------------------
// Tic-tac-toe vs minimax AI
// -----------------------------------------------------------------------------

function NoireArcade_TTTWinner(board) {
    var lines = [[0,1,2],[3,4,5],[6,7,8],[0,3,6],[1,4,7],[2,5,8],[0,4,8],[2,4,6]];
    for (var i = 0; i < lines.length; i++) {
        var a = lines[i][0], b = lines[i][1], c = lines[i][2];
        if (board[a] && board[a] === board[b] && board[a] === board[c]) return board[a];
    }
    for (var j = 0; j < 9; j++) if (!board[j]) return null;
    return "draw";
}

function NoireArcade_TTTMinimax(board, isAI, depth) {
    var winner = NoireArcade_TTTWinner(board);
    if (winner === "O") return 10 - depth;
    if (winner === "X") return depth - 10;
    if (winner === "draw") return 0;
    if (isAI) {
        var best = -999;
        for (var i = 0; i < 9; i++) if (!board[i]) {
            board[i] = "O";
            var score = NoireArcade_TTTMinimax(board, false, depth + 1);
            board[i] = "";
            if (score > best) best = score;
        }
        return best;
    }
    var worst = 999;
    for (var j = 0; j < 9; j++) if (!board[j]) {
        board[j] = "X";
        var result = NoireArcade_TTTMinimax(board, true, depth + 1);
        board[j] = "";
        if (result < worst) worst = result;
    }
    return worst;
}

function NoireArcade_TTTInit(id) {
    ctx[id].boardTTT = ["", "", "", "", "", "", "", "", ""];
    ctx[id].winnerTTT = null;
    ctx[id].turnTTT = "X";
    NoireArcade_DrawTTT(id);
}

function NoireArcade_TTTMove(id, index) {
    var c = ctx[id];
    if (c.winnerTTT || c.boardTTT[index]) return;
    c.boardTTT[index] = "X";
    c.winnerTTT = NoireArcade_TTTWinner(c.boardTTT);
    if (!c.winnerTTT) {
        var bestScore = -999, bestMove = -1;
        for (var i = 0; i < 9; i++) if (!c.boardTTT[i]) {
            c.boardTTT[i] = "O";
            var score = NoireArcade_TTTMinimax(c.boardTTT, false, 0);
            c.boardTTT[i] = "";
            if (score > bestScore) { bestScore = score; bestMove = i; }
        }
        if (bestMove >= 0) c.boardTTT[bestMove] = "O";
        c.winnerTTT = NoireArcade_TTTWinner(c.boardTTT);
    }
    NoireArcade_DrawTTT(id);
}

function NoireArcade_DrawTTT(id) {
    var c = ctx[id];
    ui.clearWindow(id, 50, 400);
    var status = c.winnerTTT === "X" ? "Ты выиграл!" : (c.winnerTTT === "O" ? "Компьютер выиграл." : (c.winnerTTT === "draw" ? "Ничья." : "Твой ход — X. Компьютер — O."));
    NoireArcade_DrawGameHeader(id, "КРЕСТИКИ-НОЛИКИ", status);
    ui.button(id, 90, 172, 124, 392, 392, "", 0, color.dark4, 1.00);
    for (var i = 0; i < 9; i++) {
        var mark = c.boardTTT[i];
        var bg = mark === "X" ? color.blue3 : (mark === "O" ? color.purple3 : color.windowHeader);
        ui.button(id, 100 + i, 180 + (i % 3) * 128, 132 + Math.floor(i / 3) * 128, 116, 116, mark, UI.CENTER | UI.BOLD, bg, 1.75);
    }
    NoireArcade_DrawSideInfo(id, "ПРАВИЛА", "Ты: X", "Компьютер: O", "Собери три знака в ряд.\nКомпьютер использует minimax: победить его нельзя, но ничья возможна.");
    if (c.winnerTTT) NoireArcade_Label(id, 305, 580, 375, 245, 42, status, 0.82, c.winnerTTT === "X" ? color.green : color.accent3);
}

// -----------------------------------------------------------------------------
// Minesweeper
// -----------------------------------------------------------------------------

function NoireArcade_MinesInitBoard(id, safeIndex) {
    var c = ctx[id];
    c.mineCells = [];
    c.mineNear = [];
    c.mineFlags = [];
    c.mineShown = [];
    for (var i = 0; i < 64; i++) {
        c.mineCells[i] = false;
        c.mineNear[i] = 0;
        c.mineFlags[i] = false;
        c.mineShown[i] = false;
    }
    var placed = 0;
    while (placed < 10) {
        var cell = Math.floor(Math.random() * 64);
        if (cell === safeIndex || c.mineCells[cell]) continue;
        c.mineCells[cell] = true;
        placed++;
    }
    for (var y = 0; y < 8; y++) for (var x = 0; x < 8; x++) {
        var count = 0;
        for (var dy = -1; dy <= 1; dy++) for (var dx = -1; dx <= 1; dx++) {
            var nx = x + dx, ny = y + dy;
            if (nx >= 0 && nx < 8 && ny >= 0 && ny < 8 && c.mineCells[ny * 8 + nx]) count++;
        }
        c.mineNear[y * 8 + x] = count;
    }
}

function NoireArcade_MinesInit(id) {
    var c = ctx[id];
    c.mineFirst = true;
    c.mineOver = false;
    c.mineWin = false;
    c.mineRevealed = 0;
    c.mineFlagCount = 0;
    NoireArcade_MinesInitBoard(id, -1);
    NoireArcade_DrawMines(id);
}

function NoireArcade_MinesReveal(id, index) {
    var c = ctx[id];
    if (c.mineOver || c.mineShown[index] || c.mineFlags[index]) return;
    if (c.mineFirst) {
        c.mineFirst = false;
        if (c.mineCells[index]) NoireArcade_MinesInitBoard(id, index);
    }
    if (c.mineCells[index]) {
        c.mineOver = true;
        NoireArcade_DrawMines(id);
        return;
    }
    var queue = [index];
    var visited = [];
    while (queue.length > 0) {
        var cell = queue.shift();
        if (visited[cell] || c.mineShown[cell] || c.mineFlags[cell]) continue;
        visited[cell] = true;
        c.mineShown[cell] = true;
        c.mineRevealed++;
        if (c.mineNear[cell] === 0) {
            var x = cell % 8, y = Math.floor(cell / 8);
            for (var dy = -1; dy <= 1; dy++) for (var dx = -1; dx <= 1; dx++) {
                var nx = x + dx, ny = y + dy;
                if (nx >= 0 && nx < 8 && ny >= 0 && ny < 8) {
                    var next = ny * 8 + nx;
                    if (!c.mineShown[next] && !c.mineCells[next]) queue.push(next);
                }
            }
        }
    }
    if (c.mineRevealed >= 54) { c.mineWin = true; c.mineOver = true; }
    NoireArcade_DrawMines(id);
}

function NoireArcade_MinesFlag(id, index) {
    var c = ctx[id];
    if (c.mineOver || c.mineShown[index]) return;
    c.mineFlags[index] = !c.mineFlags[index];
    c.mineFlagCount += c.mineFlags[index] ? 1 : -1;
    NoireArcade_DrawMines(id);
}

function NoireArcade_DrawMines(id) {
    var c = ctx[id];
    ui.clearWindow(id, 50, 400);
    var status = c.mineWin ? "Поле очищено! Победа." : (c.mineOver ? "Ты подорвался. Начни заново." : "ЛКМ — открыть · ПКМ — флаг");
    NoireArcade_DrawGameHeader(id, "САПЁР", status);
    ui.button(id, 90, 72, 126, 390, 390, "", 0, color.dark4, 1.00);
    var numbers = [color.grey, color.blue3, color.green3, color.red3, color.purple3, color.orange3, color.accent3, color.white, color.grey];
    for (var i = 0; i < 64; i++) {
        var text = "";
        var bg = color.windowHeader;
        if (c.mineFlags[i]) { text = "F"; bg = color.orange4; }
        else if (c.mineShown[i]) {
            bg = color.dark3;
            if (c.mineCells[i]) { text = "X"; bg = color.red3; }
            else if (c.mineNear[i] > 0) text = String(c.mineNear[i]);
        } else if (c.mineOver && c.mineCells[i]) { text = "X"; bg = color.red3; }
        ui.button(id, 100 + i, 80 + (i % 8) * 46, 134 + Math.floor(i / 8) * 46, 40, 40, text, UI.CENTER | UI.BOLD, bg, 1.00);
        if (c.mineShown[i] && c.mineNear[i] > 0 && !c.mineCells[i]) api.element(id, 100 + i, "colorText", numbers[c.mineNear[i]]);
    }
    NoireArcade_DrawSideInfo(id, "САПЁР", "Мины: 10", "Флаги: " + c.mineFlagCount + "/10", c.mineWin ? "Чисто. Ни одной ошибки." : (c.mineOver ? "Поражение.\nНажми «ЗАНОВО»." : "Число показывает мины\nв соседних клетках.\nПервый клик безопасен."));
    if (c.mineOver) NoireArcade_Label(id, 305, 580, 375, 245, 42, c.mineWin ? "ПОБЕДА!" : "МИНА!", 0.88, c.mineWin ? color.green : color.red3);
}

// -----------------------------------------------------------------------------
// Memory pairs
// -----------------------------------------------------------------------------

function NoireArcade_MemoryInit(id) {
    var c = ctx[id];
    var symbols = ["A", "B", "C", "D", "E", "F", "G", "H"];
    c.memoryCards = [];
    for (var i = 0; i < symbols.length; i++) { c.memoryCards.push(symbols[i]); c.memoryCards.push(symbols[i]); }
    for (var j = c.memoryCards.length - 1; j > 0; j--) {
        var k = Math.floor(Math.random() * (j + 1));
        var temp = c.memoryCards[j]; c.memoryCards[j] = c.memoryCards[k]; c.memoryCards[k] = temp;
    }
    c.memoryOpen = [];
    c.memoryMatched = [];
    for (var m = 0; m < 16; m++) { c.memoryOpen[m] = false; c.memoryMatched[m] = false; }
    c.memoryFirst = -1;
    c.memorySecond = -1;
    c.memoryLocked = false;
    c.memoryHideAt = 0;
    c.memoryMoves = 0;
    c.memoryPairs = 0;
    NoireArcade_DrawMemory(id);
}

function NoireArcade_MemoryPick(id, index) {
    var c = ctx[id];
    if (c.memoryLocked || c.memoryMatched[index] || c.memoryOpen[index]) return;
    c.memoryOpen[index] = true;
    if (c.memoryFirst < 0) c.memoryFirst = index;
    else {
        c.memorySecond = index;
        c.memoryMoves++;
        if (c.memoryCards[c.memoryFirst] === c.memoryCards[c.memorySecond]) {
            c.memoryMatched[c.memoryFirst] = true;
            c.memoryMatched[c.memorySecond] = true;
            c.memoryPairs++;
            c.memoryFirst = -1;
            c.memorySecond = -1;
        } else {
            c.memoryLocked = true;
            c.memoryHideAt = Date.now() + 850;
        }
    }
    NoireArcade_DrawMemory(id);
}

function NoireArcade_DrawMemory(id) {
    var c = ctx[id];
    ui.clearWindow(id, 50, 400);
    NoireArcade_DrawGameHeader(id, "ПАМЯТЬ", "Открывай по две карточки. Совпавшие пары останутся открытыми.");
    ui.button(id, 90, 92, 126, 390, 390, "", 0, color.dark4, 1.00);
    for (var i = 0; i < 16; i++) {
        var shown = c.memoryOpen[i] || c.memoryMatched[i];
        var text = shown ? c.memoryCards[i] : "?";
        var bg = c.memoryMatched[i] ? color.green3 : (shown ? color.accent3 : color.windowHeader);
        ui.button(id, 100 + i, 102 + (i % 4) * 94, 136 + Math.floor(i / 4) * 94, 84, 84, text, UI.CENTER | UI.BOLD, bg, 1.35);
    }
    var status = c.memoryPairs === 8 ? "Все пары найдены! Красиво." : "Найдено пар: " + c.memoryPairs + "/8";
    NoireArcade_DrawSideInfo(id, "ПАМЯТЬ", "Ходы: " + c.memoryMoves, "Пары: " + c.memoryPairs + "/8", c.memoryPairs === 8 ? "Ты очистил все карточки." : "Запоминай позиции.\nДве разные карточки\nзакроются через секунду.");
    if (c.memoryPairs === 8) NoireArcade_Label(id, 305, 580, 375, 245, 42, "ПОБЕДА!", 0.88, color.green);
}

// -----------------------------------------------------------------------------
// Input, update and window controls
// -----------------------------------------------------------------------------

function NoireArcade_Key(key, id) {
    var c = ctx[id];
    if (!c) return;
    if (key === KEY.ESCAPE && c.mode !== "menu") { NoireArcade_DrawMenu(id); return; }
    if (c.mode === "snake") {
        if (key === KEY.UPARROW || key === KEY.W) {
            if (c.snakeNextDir.y !== 1) c.snakeNextDir = { x: 0, y: -1 };
        } else if (key === KEY.DOWNARROW || key === KEY.S) {
            if (c.snakeNextDir.y !== -1) c.snakeNextDir = { x: 0, y: 1 };
        } else if (key === KEY.LEFTARROW || key === KEY.A) {
            if (c.snakeNextDir.x !== 1) c.snakeNextDir = { x: -1, y: 0 };
        } else if (key === KEY.RIGHTARROW || key === KEY.D) {
            if (c.snakeNextDir.x !== -1) c.snakeNextDir = { x: 1, y: 0 };
        }
    } else if (c.mode === "2048") {
        if (key === KEY.UPARROW || key === KEY.W) NoireArcade_2048Move(id, "up");
        else if (key === KEY.DOWNARROW || key === KEY.S) NoireArcade_2048Move(id, "down");
        else if (key === KEY.LEFTARROW || key === KEY.A) NoireArcade_2048Move(id, "left");
        else if (key === KEY.RIGHTARROW || key === KEY.D) NoireArcade_2048Move(id, "right");
    }
}

function NoireArcade_Call(id, eid, key) {
    if (key !== KEY.MOUSE1 && key !== KEY.MOUSE2 && key !== KEY.ENTER) return;
    var c = ctx[id];
    if (!c) return;
    if (eid === 51) { NoireArcade_DrawMenu(id); return; }
    if (eid === 52) { NoireArcade_Restart(id); return; }
    if (c.mode === "menu") {
        if (eid === 60 || eid === 120 || eid === 130 || eid === 140) NoireArcade_SetMode(id, "snake");
        else if (eid === 61 || eid === 121 || eid === 131 || eid === 141) NoireArcade_SetMode(id, "2048");
        else if (eid === 62 || eid === 122 || eid === 132 || eid === 142) NoireArcade_SetMode(id, "ttt");
        else if (eid === 63 || eid === 123 || eid === 133 || eid === 143) NoireArcade_SetMode(id, "mines");
        else if (eid === 64 || eid === 124 || eid === 134 || eid === 144) NoireArcade_SetMode(id, "memory");
        return;
    }
    if (eid < 100 || eid >= 300) return;
    var index = eid - 100;
    if (c.mode === "ttt" && index >= 0 && index < 9 && key === KEY.MOUSE1) NoireArcade_TTTMove(id, index);
    else if (c.mode === "mines" && index >= 0 && index < 64) {
        if (key === KEY.MOUSE2) NoireArcade_MinesFlag(id, index);
        else NoireArcade_MinesReveal(id, index);
    } else if (c.mode === "memory" && index >= 0 && index < 16 && key === KEY.MOUSE1) NoireArcade_MemoryPick(id, index);
}

function NoireArcade_Update(id) {
    var c = ctx[id];
    if (!c) return;
    if (api.window(id, "minimized")) api.element(id, c.minimize, "colorBackground", color.accent3);
    else api.element(id, c.minimize, "colorBackground", color.windowButton);
    if (api.window(id, "pinned")) api.element(id, c.pin, "colorBackground", color.accent3);
    else api.element(id, c.pin, "colorBackground", color.windowButton);
    if (api.window(id, "linked")) api.element(id, c.link, "colorBackground", color.accent3);
    else api.element(id, c.link, "colorBackground", color.windowButton);
    if (api.window(id, "keyboardCapture")) api.element(id, c.keyboard, "colorBackground", color.accent3);
    else api.element(id, c.keyboard, "colorBackground", color.windowButton);

    var now = Date.now();
    if (c.mode === "snake") NoireArcade_SnakeTick(id, now);
    if (c.mode === "memory" && c.memoryLocked && now >= c.memoryHideAt) {
        c.memoryOpen[c.memoryFirst] = false;
        c.memoryOpen[c.memorySecond] = false;
        c.memoryFirst = -1;
        c.memorySecond = -1;
        c.memoryLocked = false;
        NoireArcade_DrawMemory(id);
    }
}

function NoireArcade_BackgroundUpdate(id) {
}

function NoireArcade_Shutdown(id) {
}

function NoireArcade_Exit(id) {
    NoireArcade_Shutdown(id);
    ui.closeWindow(ctx[id].self);
    delete ctx[id];
}

function NoireArcade_Minimize(id) {
    var value = !api.window(id, "minimized");
    api.window(id, "minimized", value);
    api.element(id, ctx[id].minimize, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireArcade_Pin(id) {
    var value = !api.window(id, "pinned");
    api.window(id, "pinned", value);
    api.element(id, ctx[id].pin, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireArcade_Link(id) {
    var value = !api.window(id, "linked");
    if (value) ui.teleportWindowToPlayer(id, 128);
    api.window(id, "linked", value);
    api.element(id, ctx[id].link, "colorBackground", value ? color.accent3 : color.windowButton);
}

function NoireArcade_Keyboard(id) {
    var value = !api.window(id, "keyboardCapture");
    api.window(id, "keyboardCapture", value);
    api.element(id, ctx[id].keyboard, "colorBackground", value ? color.accent3 : color.windowButton);
}

app.register("noire.arcade", "Noire Arcade", NoireArcade_Init, NoireArcade_Key, NoireArcade_Call, NoireArcade_Update, NoireArcade_BackgroundUpdate, NoireArcade_Shutdown);
