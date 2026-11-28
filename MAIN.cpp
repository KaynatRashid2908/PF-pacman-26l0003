#include <SFML/Graphics.hpp>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include<cstdlib>
#include<ctime>

using namespace std;

// ---------- Constants ----------
const int TILE = 30;
const int ROWS = 21;
const int COLS = 19;
const int HUD = 50;
const int WIN_W = COLS * TILE;          // 570
const int WIN_H = ROWS * TILE + HUD;    // 680
const int UP = 1;
const int DOWN = 2;
const int LEFT = 3;
const int RIGHT = 4;
const int PLAYER_SPEED_FRAMES = 8;
const int GHOST_MOVE_FRAMES = 10;
constexpr int GHOST_COUNT = 4;
const int BLUE_GHOST_MOVE_FRAMES = 16;
const int GHOST_EAT_SCORE = 200;
const int START_LIVES = 3;

const sf::Color GHOST_COLORS[GHOST_COUNT] =
{
    sf::Color::Red,                // ghost 0 (chaser)
    sf::Color(255, 184, 255),      // ghost 1 (wanderer)
    sf::Color::Cyan,               // ghost 2 (chaser)
    sf::Color(255, 184, 82)        // ghost 3 (wanderer)
};
const sf::Color BLUE_GHOST_COLOR(33, 33, 255);


const int MENU = 0, PLAYING = 1, GAME_OVER = 2;
const int MENU_ITEMS = 3;
const int MENU_NEW_GAME = 0, MENU_CONTINUE = 1, MENU_EXIT = 2;

// Maze symbols (must match maze.txt exactly)
const char WALL = '#', PELLET = '.', POWER = 'o', EMPTY = '-';
const char PLAYER_START = 'P', GHOST_START = 'G';
const int PELLET_SCORE = 10;
const int POWER_PELLET_SCORE = 50;      // spec: 50 points
const int POWER_MODE_FRAMES = 300;      // 5 seconds at 60 FPS
const string SAVE_FILE = "savegame.txt";

// ---------- Globals ----------
char maze[ROWS][COLS];
int gameState = MENU;
int playerRow = 0;
int playerCol = 0;
int ghostRow[GHOST_COUNT];
int ghostCol[GHOST_COUNT];
int ghostDir[GHOST_COUNT];          // 0 = no direction yet
int ghostStartRow[GHOST_COUNT];
int ghostStartCol[GHOST_COUNT];
int ghostPrevRow[GHOST_COUNT];
int ghostPrevCol[GHOST_COUNT];
int ghostMoveCounter[GHOST_COUNT];
bool ghostBlue[GHOST_COUNT];

int playerStartRow = 0, playerStartCol = 0;
int playerPrevRow = 0, playerPrevCol = 0;
int lives = START_LIVES;

int requestedDirection = 0;   // 0 none, 1 up, 2 down, 3 left, 4 right
int moveCounter = 0;

int score = 0;
int pelletsRemaining = 0;
bool powerModeActive = false;
int powerModeTimer = 0;

bool mazeLoaded = false;
string mazeError = "";
sf::Font hudFont;
bool hudFontLoaded = false; 
int menuSelection = MENU_NEW_GAME;
bool playerWon = false;
string menuMessage = "";
bool loadMaze();

// ---------- Functions ----------

void startNewGame()
{
    if (loadMaze())
    {
        menuMessage = "";
        gameState = PLAYING;
    }
    else
    {
        menuMessage = mazeError;
    }
}

bool isOpenCell(char grid[ROWS][COLS], int row, int col)
{
    return row >= 0 && row < ROWS && col >= 0 && col < COLS && grid[row][col] != WALL;
}

void saveGame()
{
    ofstream file(SAVE_FILE);
    if (!file.is_open())
    {
        menuMessage = "Could not save the game";
        return;
    }

    file << score << " " << lives << "\n";
    file << playerRow << " " << playerCol << "\n";
    for (int i = 0; i < GHOST_COUNT; i++)
    {
        file << ghostRow[i] << " " << ghostCol[i];
        if (i < GHOST_COUNT - 1)
            file << " ";
    }
    file << "\n";

    for (int row = 0; row < ROWS; row++)
    {
        for (int col = 0; col < COLS; col++)
            file << maze[row][col];
        file << "\n";
    }
}

void clearSaveFile()
{
    ofstream file(SAVE_FILE);     // opening it empties the file
    file.close();
}

void endGame(bool won)
{
    playerWon = won;
    gameState = GAME_OVER;
    clearSaveFile();              // a finished game cannot be continued
}

void continueGame()
{
    ifstream file(SAVE_FILE);
    if (!file.is_open() || file.peek() == ifstream::traits_type::eof())
    {
        menuMessage = "No saved game";
        return;
    }

    // 1) Read everything into temporary variables first
    int savedScore = 0, savedLives = 0, savedPlayerRow = 0, savedPlayerCol = 0;
    int savedGhostRow[GHOST_COUNT] = {};
    int savedGhostCol[GHOST_COUNT] = {};
    char savedMaze[ROWS][COLS] = {};
    int savedPellets = 0;
    bool ok = true;

    if (!(file >> savedScore >> savedLives >> savedPlayerRow >> savedPlayerCol))
        ok = false;

    for (int i = 0; ok && i < GHOST_COUNT; i++)
    {
        if (!(file >> savedGhostRow[i] >> savedGhostCol[i]))
            ok = false;
    }

    if (ok)
        file.ignore(numeric_limits<streamsize>::max(), '\n');

    for (int row = 0; ok && row < ROWS; row++)
    {
        string line;
        if (!getline(file, line) || (int)line.length() < COLS)
        {
            ok = false;
            break;
        }
        for (int col = 0; col < COLS; col++)
        {
            char c = line[col];
            if (c != WALL && c != PELLET && c != POWER && c != EMPTY)
            {
                ok = false;
                break;
            }
            savedMaze[row][col] = c;
            if (c == PELLET || c == POWER)
                savedPellets++;
        }
    }

    // 2) Check that the numbers make sense
    if (ok)
    {
        if (savedScore < 0 || savedLives < 1 || savedLives > START_LIVES || savedPellets == 0)
            ok = false;
        else if (!isOpenCell(savedMaze, savedPlayerRow, savedPlayerCol))
            ok = false;

        for (int i = 0; ok && i < GHOST_COUNT; i++)
        {
            if (!isOpenCell(savedMaze, savedGhostRow[i], savedGhostCol[i]))
                ok = false;
        }
    }

    if (!ok)
    {
        menuMessage = "Save file is damaged";
        return;
    }

    // 3) loadMaze() gives the start positions and resets everything
    //    (directions, blue mode, timers). Then the saved values go on top.
    if (!loadMaze())
    {
        menuMessage = mazeError;
        return;
    }

    score = savedScore;
    lives = savedLives;
    playerRow = savedPlayerRow;
    playerCol = savedPlayerCol;

    for (int i = 0; i < GHOST_COUNT; i++)
    {
        ghostRow[i] = savedGhostRow[i];
        ghostCol[i] = savedGhostCol[i];
        ghostPrevRow[i] = ghostRow[i];
        ghostPrevCol[i] = ghostCol[i];
    }

    pelletsRemaining = 0;                      // count the pellets again
    for (int row = 0; row < ROWS; row++)
    {
        for (int col = 0; col < COLS; col++)
        {
            maze[row][col] = savedMaze[row][col];
            if (maze[row][col] == PELLET || maze[row][col] == POWER)
                pelletsRemaining++;
        }
    }

    menuMessage = "";
    gameState = PLAYING;
}

void handleInput(sf::RenderWindow& window)
{
    while (const optional event = window.pollEvent())
    {
        if (event->is<sf::Event::Closed>())
        {
            window.close();
        }
        else if (const auto* key = event->getIf<sf::Event::KeyPressed>())
        {
            if (key->code == sf::Keyboard::Key::Up || key->code == sf::Keyboard::Key::W)
                requestedDirection = UP;
            else if (key->code == sf::Keyboard::Key::Down || key->code == sf::Keyboard::Key::S)
                requestedDirection = DOWN;
            else if (key->code == sf::Keyboard::Key::Left || key->code == sf::Keyboard::Key::A)
                requestedDirection = LEFT;
            else if (key->code == sf::Keyboard::Key::Right || key->code == sf::Keyboard::Key::D)
                requestedDirection = RIGHT;

            switch (gameState)
            {
            case MENU:
                if (key->code == sf::Keyboard::Key::Up || key->code == sf::Keyboard::Key::W)
                {
                    menuSelection = (menuSelection + MENU_ITEMS - 1) % MENU_ITEMS;
                    menuMessage = "";
                }
                else if (key->code == sf::Keyboard::Key::Down || key->code == sf::Keyboard::Key::S)
                {
                    menuSelection = (menuSelection + 1) % MENU_ITEMS;
                    menuMessage = "";
                }
                else if (key->code == sf::Keyboard::Key::Enter)
                {
                    if (menuSelection == MENU_NEW_GAME)
                        startNewGame();
                    else if (menuSelection == MENU_CONTINUE)
                        continueGame();
                    else
                        window.close();
                }
                break;
            case PLAYING:
                if (key->code == sf::Keyboard::Key::Escape)
                {
                    saveGame();
                    gameState = MENU;
                }
                break;
            case GAME_OVER:
                if (key->code == sf::Keyboard::Key::Enter)
                    gameState = MENU;
                break;
            }

        }
    }
}

bool canMove(int row, int col)
{
    if (!mazeLoaded)
    {
        return false;
    }
    if (row < 0 || row >= ROWS)
    {
        return false;
    }
    if (col < 0 || col >= COLS)
    {
        return false;
    }
    if (maze[row][col] == WALL)
    {
        return false;
    }
    return true;
}
int oppositeDirection(int dir)
{
    if (dir == UP) return DOWN;
    if (dir == DOWN) return UP;
    if (dir == LEFT) return RIGHT;
    if (dir == RIGHT) return LEFT;
    return 0;
}

void getNextCell(int row, int col, int dir, int& newRow, int& newCol)
{
    newRow = row;
    newCol = col;
    if (dir == UP) newRow--;
    else if (dir == DOWN) newRow++;
    else if (dir == LEFT) newCol--;
    else if (dir == RIGHT) newCol++;
}

int distanceToPlayer(int row, int col)
{
    return abs(row - playerRow) + abs(col - playerCol);
}

void sendGhostHome(int i)
{
    ghostRow[i] = ghostStartRow[i];
    ghostCol[i] = ghostStartCol[i];
    ghostPrevRow[i] = ghostRow[i];
    ghostPrevCol[i] = ghostCol[i];
    ghostDir[i] = 0;
    ghostMoveCounter[i] = 0;
    ghostBlue[i] = false;
}

void resetGhosts()
{
    for (int i = 0; i < GHOST_COUNT; i++)
        sendGhostHome(i);
}

void turnGhostsBlue()
{
    for (int i = 0; i < GHOST_COUNT; i++)
        ghostBlue[i] = true;
}

void turnGhostsNormal()
{
    for (int i = 0; i < GHOST_COUNT; i++)
        ghostBlue[i] = false;
}

// Returns the direction ghost i should take, or 0 if it cannot move.
int chooseGhostDirection(int i)
{
    const int order[4] = { UP, LEFT, DOWN, RIGHT };   // tie-break order
    int options[4];
    int count = 0;
    int back = oppositeDirection(ghostDir[i]);

    for (int k = 0; k < 4; k++)
    {
        int d = order[k];
        if (d == back)
            continue;                                  // never turn back...
        int r, c;
        getNextCell(ghostRow[i], ghostCol[i], d, r, c);
        if (canMove(r, c))
            options[count++] = d;
    }

    if (count == 0)                                    // ...unless it is the only way
    {
        if (back == 0)
            return 0;
        int r, c;
        getNextCell(ghostRow[i], ghostCol[i], back, r, c);
        return canMove(r, c) ? back : 0;
    }

    bool chaser = (i == 0 || i == 2) && !ghostBlue[i];
    if (!chaser)
        return options[rand() % count];                // wanderers and blue ghosts

    int best = options[0];
    int r, c;
    getNextCell(ghostRow[i], ghostCol[i], best, r, c);
    int bestDist = distanceToPlayer(r, c);

    for (int k = 1; k < count; k++)
    {
        getNextCell(ghostRow[i], ghostCol[i], options[k], r, c);
        int dist = distanceToPlayer(r, c);
        if (dist < bestDist)                           // strict < keeps up, left, down, right order on ties
        {
            bestDist = dist;
            best = options[k];
        }
    }
    return best;
}

void moveGhosts()
{
    for (int i = 0; i < GHOST_COUNT; i++)
    {
        ghostMoveCounter[i]++;
        int needed = ghostBlue[i] ? BLUE_GHOST_MOVE_FRAMES : GHOST_MOVE_FRAMES;
        if (ghostMoveCounter[i] < needed)
            continue;
        ghostMoveCounter[i] = 0;
        int dir = chooseGhostDirection(i);
        if (dir == 0)
            continue;
        int r, c;
        getNextCell(ghostRow[i], ghostCol[i], dir, r, c);
        ghostRow[i] = r;
        ghostCol[i] = c;
        ghostDir[i] = dir;
    }
}

void savePreviousPositions()
{
    playerPrevRow = playerRow;
    playerPrevCol = playerCol;
    for (int i = 0; i < GHOST_COUNT; i++)
    {
        ghostPrevRow[i] = ghostRow[i];
        ghostPrevCol[i] = ghostCol[i];
    }
}

void playerCaught()
{
    lives--;
    if (lives <= 0)
    {
        endGame(false);
        return;
    }
    playerRow = playerStartRow;
    playerCol = playerStartCol;
    requestedDirection = 0;
    moveCounter = 0;
    powerModeActive = false;
    powerModeTimer = 0;
    resetGhosts();
}

// Returns true if the player was caught.
bool checkGhostCollisions()
{
    for (int i = 0; i < GHOST_COUNT; i++)
    {
        // Case 1: same cell after moving
        bool sameCell = (playerRow == ghostRow[i] && playerCol == ghostCol[i]);

        // Case 2: they swapped cells in the same step
        bool swapped = (playerRow == ghostPrevRow[i] && playerCol == ghostPrevCol[i] &&
            ghostRow[i] == playerPrevRow && ghostCol[i] == playerPrevCol);

        if (!sameCell && !swapped)
            continue;

        if (ghostBlue[i])
        {
            score += GHOST_EAT_SCORE;
            sendGhostHome(i);
        }
        else
        {
            playerCaught();
            return true;
        }
    }
    return false;
}

// Eats whatever is under the player. Called after every successful player move.
void checkPelletCollection()
{
    char currentTile = maze[playerRow][playerCol];

    if (currentTile == PELLET)
    {
        score += PELLET_SCORE;
        maze[playerRow][playerCol] = EMPTY;
        pelletsRemaining--;
    }
    else if (currentTile == POWER)
    {
        score += POWER_PELLET_SCORE;
        maze[playerRow][playerCol] = EMPTY;
        pelletsRemaining--;
        // Starts blue mode, or restarts the 5 seconds if it is already running.
        powerModeActive = true;
        powerModeTimer = POWER_MODE_FRAMES;
        turnGhostsBlue();                

     
    }

    if (pelletsRemaining <= 0)
    {
        endGame(true);

    }
}

void updatePowerMode()
{
    if (!powerModeActive)
    {
        return;
    }

    powerModeTimer--;

    if (powerModeTimer <= 0)
    {
        powerModeTimer = 0;
        powerModeActive = false;
        turnGhostsNormal();
    }
}

void movePlayer()
{
    if (requestedDirection == 0)
    {
        return;
    }

    moveCounter++;

    if (moveCounter < PLAYER_SPEED_FRAMES)
    {
        return;
    }

    moveCounter = 0;

    int newRow = playerRow;
    int newCol = playerCol;

    if (requestedDirection == UP)
    {
        newRow--;
    }
    else if (requestedDirection == DOWN)
    {
        newRow++;
    }
    else if (requestedDirection == LEFT)
    {
        newCol--;
    }
    else if (requestedDirection == RIGHT)
    {
        newCol++;
    }

    // A direction towards a wall is ignored.
    if (!canMove(newRow, newCol))
    {
        return;
    }

    playerRow = newRow;
    playerCol = newCol;

    checkPelletCollection();
}

void updateGame()
{
    switch (gameState)
    {
    case MENU:
        break;
    case PLAYING:
        updatePowerMode();
        savePreviousPositions();
        movePlayer();
        if (gameState != PLAYING)
            break;      // player just won
        if (checkGhostCollisions())
            break;    // caught right after the player moved
        if(requestedDirection!=0)
        moveGhosts();
        checkGhostCollisions();               // caught after the ghosts moved
        break;
    
       
    case GAME_OVER:
        break;
   
    }
}
bool loadHudFont()
{
    const string paths[] = {
    "arial.ttf",
    "C:/Windows/Fonts/arial.ttf",
    "/System/Library/Fonts/Supplemental/Arial.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    };
    for (const string& path : paths)
    {
        if (hudFont.openFromFile(path))
        {
            hudFontLoaded = true;
            return true;
        }
    }
    hudFontLoaded = false;
    return false;
}
void drawHUD(sf::RenderWindow& window)
{
    sf::RectangleShape strip({ (float)WIN_W,(float)HUD });
    strip.setFillColor(sf::Color(15, 15, 40));
    window.draw(strip);
    if (hudFontLoaded)
    {
        sf::Text scoreText(hudFont, "SCORE:" + to_string(score), 24);
        scoreText.setFillColor(sf::Color::White);
        scoreText.setPosition({ 15.f,10.f });
        window.draw(scoreText);

        sf::Text livesText(hudFont, "LIVES:", 24);
        livesText.setFillColor(sf::Color::White);
        livesText.setPosition({ 330.f, 10.f });
        window.draw(livesText);

    }
    for (int i = 0;i < lives;i++)
    {
        sf::CircleShape life(10.f);
        life.setFillColor(sf::Color::Yellow);
        life.setPosition({ 430.f + i * 30.f,15.f });
        window.draw(life);
    }

}
void drawCenteredText(sf::RenderWindow& window, const string& str,
    unsigned size, float y, sf::Color color)
{
    if (!hudFontLoaded)
        return;

    sf::Text text(hudFont, str, size);
    text.setFillColor(color);
    sf::FloatRect bounds = text.getLocalBounds();
    text.setOrigin({ bounds.position.x + bounds.size.x / 2.f, 0.f });
    text.setPosition({ WIN_W / 2.f, y });
    window.draw(text);
}

void drawMenu(sf::RenderWindow& window)
{
    drawCenteredText(window, "PAC-MAN", 56, 120.f, sf::Color::Yellow);

    const string items[MENU_ITEMS] = { "New Game", "Continue", "Exit" };
    for (int i = 0; i < MENU_ITEMS; i++)
    {
        bool selected = (i == menuSelection);
        string label = selected ? "> " + items[i] + " <" : items[i];
        sf::Color color = selected ? sf::Color::Yellow : sf::Color::White;
        drawCenteredText(window, label, 30, 250.f + i * 55.f, color);
    }

    if (menuMessage != "")
        drawCenteredText(window, menuMessage, 20, 450.f, sf::Color::Red);

    drawCenteredText(window, "Up/Down to choose, Enter to select", 18, 600.f,
        sf::Color(150, 150, 150));
}

void drawGameOverScreen(sf::RenderWindow& window)
{
    string title = playerWon ? "YOU WIN" : "GAME OVER";
    sf::Color color = playerWon ? sf::Color::Green : sf::Color::Red;

    drawCenteredText(window, title, 56, 200.f, color);
    drawCenteredText(window, "Final score: " + to_string(score), 32, 300.f, sf::Color::White);
    drawCenteredText(window, "Press Enter", 26, 380.f, sf::Color::Yellow);
}

void drawMaze(sf::RenderWindow& window)
{
    for (int row = 0; row < ROWS; row++)
    {
        for (int col = 0; col < COLS; col++)
        {
            float x = (float)(col * TILE);
            float y = (float)(row * TILE + HUD);     // + HUD: the HUD takes the top 50 pixels

            if (maze[row][col] == WALL)
            {
                sf::RectangleShape wall({ TILE - 2.f, TILE - 2.f });
                wall.setPosition({ x + 1.f, y + 1.f });
                wall.setFillColor(sf::Color(33, 33, 222));
                window.draw(wall);
            }
            else if (maze[row][col] == PELLET)
            {
                sf::CircleShape pellet(3.f);
                pellet.setPosition({ x + TILE / 2.f - 3.f, y + TILE / 2.f - 3.f });
                pellet.setFillColor(sf::Color(255, 220, 180));
                window.draw(pellet);
            }
            else if (maze[row][col] == POWER)
            {
                sf::CircleShape power(8.f);
                power.setPosition({ x + TILE / 2.f - 8.f, y + TILE / 2.f - 8.f });
                power.setFillColor(sf::Color::White);
                window.draw(power);
            }
        }
    }
}

void drawPlayer(sf::RenderWindow& window)
{
    sf::CircleShape player(TILE / 2.f - 3.f);
    player.setFillColor(sf::Color::Yellow);
    player.setPosition({ playerCol * (float)TILE + 3.f, playerRow * (float)TILE + HUD + 3.f });
    window.draw(player);
}

void drawGhosts(sf::RenderWindow& window)
{
    for (int i = 0; i < GHOST_COUNT; i++)
    {
        sf::RectangleShape ghost({ TILE - 6.f, TILE - 6.f });
        ghost.setFillColor(ghostBlue[i] ? BLUE_GHOST_COLOR : GHOST_COLORS[i]);
        ghost.setPosition({ ghostCol[i] * (float)TILE + 3.f, ghostRow[i] * (float)TILE + HUD + 3.f });
        window.draw(ghost);
    }
}
void drawDisc(sf::RenderWindow& window, float cx, float cy, float r, sf::Color color)
{
    sf::CircleShape disc(r);
    disc.setFillColor(color);
    disc.setPosition({ cx - r, cy - r });
    window.draw(disc);
}

void drawTriangle(sf::RenderWindow& window, sf::Vector2f a, sf::Vector2f b,
    sf::Vector2f c, sf::Color color)
{
    sf::ConvexShape tri(3);
    tri.setPoint(0, a);
    tri.setPoint(1, b);
    tri.setPoint(2, c);
    tri.setFillColor(color);
    window.draw(tri);
}
// Mixes a ghost colour with cream to get a soft pastel body
sf::Color pastelOf(sf::Color c)
{
    return sf::Color((unsigned char)(c.r * 0.35f + 165.f),
        (unsigned char)(c.g * 0.35f + 161.f),
        (unsigned char)(c.b * 0.35f + 152.f));
}

// The ghost silhouette: dome head, bell-shaped body, wavy hem and two little arms.
// "grow" makes every part a bit bigger, which is how the outline is made.
void drawGhostShape(sf::RenderWindow& window, float cx, float y, float grow, sf::Color color)
{
    drawDisc(window, cx, y + 12.f, 10.f + grow, color);                // head

    sf::ConvexShape torso(4);                                            // body, wider at the bottom
    torso.setPoint(0, { cx - 10.f - grow, y + 12.f });
    torso.setPoint(1, { cx + 10.f + grow, y + 12.f });
    torso.setPoint(2, { cx + 13.f + grow, y + 24.f });
    torso.setPoint(3, { cx - 13.f - grow, y + 24.f });
    torso.setFillColor(color);
    window.draw(torso);

    for (int k = 0; k < 4; k++)                                          // wavy hem
        drawDisc(window, cx - 9.75f + k * 6.5f, y + 24.f, 3.5f + grow, color);

    drawDisc(window, cx - 12.f, y + 17.f, 3.f + grow, color);            // left arm
    drawDisc(window, cx + 12.f, y + 17.f, 3.f + grow, color);            // right arm
}

void drawCuteGhost(sf::RenderWindow& window, int i)
{
    float x = ghostCol[i] * (float)TILE;
    float y = ghostRow[i] * (float)TILE + HUD;
    float cx = x + TILE / 2.f;

    bool blue = ghostBlue[i];
    // in the last 1.5 seconds of blue mode the ghost flashes white
    bool flashing = blue && powerModeActive && powerModeTimer < 90
        && (powerModeTimer / 10) % 2 == 0;

    sf::Color outline(95, 80, 75);
    sf::Color body = pastelOf(GHOST_COLORS[i]);
    if (blue)
        body = flashing ? sf::Color(250, 250, 250) : BLUE_GHOST_COLOR;

    drawGhostShape(window, cx, y, 1.5f, outline);     // outline first (slightly bigger)
    drawGhostShape(window, cx, y, 0.f, body);         // then the body on top

    if (blue)
    {
        // scared face: round eyes and a zigzag mouth
        sf::Color face = flashing ? sf::Color(220, 30, 30) : sf::Color::White;
        drawDisc(window, cx - 4.f, y + 14.f, 2.f, face);
        drawDisc(window, cx + 4.f, y + 14.f, 2.f, face);
        for (int k = 0; k < 4; k++)
        {
            sf::RectangleShape piece({ 3.f, 1.6f });
            piece.setPosition({ cx - 6.f + k * 4.f, y + (k % 2 == 0 ? 20.f : 18.5f) });
            piece.setFillColor(face);
            window.draw(piece);
        }
        return;
    }

    // the bow on the head uses the ghost's own colour
    sf::Color bow = GHOST_COLORS[i];
    sf::Color knot((unsigned char)(bow.r * 0.75f),
        (unsigned char)(bow.g * 0.75f),
        (unsigned char)(bow.b * 0.75f));
    float bx = cx + 6.f, by = y + 4.f;
    drawTriangle(window, { bx, by }, { bx - 5.f, by - 3.5f }, { bx - 5.f, by + 3.5f }, bow);
    drawTriangle(window, { bx, by }, { bx + 5.f, by - 3.5f }, { bx + 5.f, by + 3.5f }, bow);
    drawDisc(window, bx, by, 1.6f, knot);

    // the face looks a little in the direction the ghost is moving
    float lx = 0.f, ly = 0.f;
    if (ghostDir[i] == LEFT)       lx = -1.5f;
    else if (ghostDir[i] == RIGHT) lx = 1.5f;
    else if (ghostDir[i] == UP)    ly = -1.5f;
    else if (ghostDir[i] == DOWN)  ly = 1.5f;

    sf::Color dark(40, 30, 30);
    drawDisc(window, cx - 8.f + lx, y + 17.5f + ly, 2.3f, sf::Color(255, 140, 160, 170));   // blush
    drawDisc(window, cx + 8.f + lx, y + 17.5f + ly, 2.3f, sf::Color(255, 140, 160, 170));
    drawDisc(window, cx - 4.f + lx, y + 14.f + ly, 2.2f, dark);                             // eyes
    drawDisc(window, cx + 4.f + lx, y + 14.f + ly, 2.2f, dark);
    drawDisc(window, cx - 3.3f + lx, y + 13.3f + ly, 0.8f, sf::Color::White);               // sparkle
    drawDisc(window, cx + 4.7f + lx, y + 13.3f + ly, 0.8f, sf::Color::White);
    drawDisc(window, cx - 2.f + lx, y + 18.5f + ly, 0.9f, dark);                            // smile
    drawDisc(window, cx + lx, y + 19.5f + ly, 0.9f, dark);
    drawDisc(window, cx + 2.f + lx, y + 18.5f + ly, 0.9f, dark);
}

void drawGhostsCute(sf::RenderWindow& window)
{
    for (int i = 0; i < GHOST_COUNT; i++)
        drawCuteGhost(window, i);
}


void drawGame(sf::RenderWindow& window)
{
    window.clear(sf::Color::Black);
    switch (gameState)
    {
    case MENU:
        drawMenu(window);
        break;
    case PLAYING:
        drawMaze(window);
        drawGhostsCute(window);
        drawPlayer(window);
        drawHUD(window);
        break;
    case GAME_OVER:
        drawHUD(window);
        drawGameOverScreen(window);
        break;
    }
    window.display();
}

bool loadMaze()
{
    // Reset all game data so loading is also safe for a restart.
    score = 0;
    pelletsRemaining = 0;
    powerModeActive = false;
    powerModeTimer = 0;
    requestedDirection = 0;
    moveCounter = 0;
    mazeLoaded = false;
    lives = START_LIVES;
    playerWon = false;

    ifstream file("maze.txt");

    if (!file.is_open())
    {
        mazeError = "ERROR: Could not open maze.txt";
        return false;
    }

    int fileRows = 0;
    int fileCols = 0;

    if (!(file >> fileRows >> fileCols))
    {
        mazeError = "ERROR: First line must contain rows and columns";
        return false;
    }
    file.ignore(numeric_limits<streamsize>::max(), '\n');

    if (fileRows != ROWS || fileCols != COLS)
    {
        mazeError = "ERROR: Maze size must be 21 rows and 19 columns";
        return false;
    }

    int playerCount = 0;
    int ghostCount = 0;

    for (int row = 0; row < ROWS; row++)
    {
        string line;

        if (!getline(file, line))
        {
            mazeError = "ERROR: Maze does not have enough rows";
            return false;
        }

        for (int col = 0; col < COLS; col++)
        {
            char cell = EMPTY;

            if (col < (int)line.length())
            {
                cell = line[col];
            }

            if (cell == WALL || cell == EMPTY)
            {
                maze[row][col] = cell;
            }
            else if (cell == PELLET || cell == POWER)
            {
                maze[row][col] = cell;
                pelletsRemaining++;          // count both pellet types while loading
            }
            else if (cell == PLAYER_START)
            {
                maze[row][col] = EMPTY;
                playerRow = row;
                playerCol = col;
                playerStartRow = row;
                playerStartCol = col;
                playerCount++;
            }
            else if (cell == GHOST_START)
            {
                maze[row][col] = EMPTY;
                if (ghostCount < GHOST_COUNT)
                {
                    ghostStartRow[ghostCount] = row;
                    ghostStartCol[ghostCount] = col;

                }
                ghostCount++;
            }
            else
            {
                mazeError = "ERROR: Invalid symbol in maze.txt";
                return false;
            }
        }
    }

    if (playerCount != 1)
    {
        mazeError = "ERROR: Maze must contain exactly one P player start";
        return false;
    }

    if (ghostCount != GHOST_COUNT)
    {
        
            mazeError = "ERROR: Maze must contain exactly 4 G ghost starts";
        return false;
    }

    if (pelletsRemaining == 0)
    {
        mazeError = "ERROR: Maze has no pellets";
        return false;
    }
    resetGhosts();

    mazeLoaded = true;
    return true;
}

int main()
{
    sf::RenderWindow window(sf::VideoMode({ WIN_W, WIN_H }), "Pac-Man");
    window.setFramerateLimit(60);
    window.setKeyRepeatEnabled(false);
    srand((unsigned)time(0));

    if (!loadHudFont())
        cout << "could not load arial.ttf,score text will not show\n";

   


    while (window.isOpen())
    {
        handleInput(window);
        updateGame();
        drawGame(window);
    }
    return 0;
}