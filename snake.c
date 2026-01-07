/*
 * TERMINAL SNAKE GAME
 * 
 * A pure C implementation of Snake for Linux/macOS terminals.
 * 
 * COMPILATION:
 *   gcc snake.c -o snake
 * 
 * RUNNING:
 *   ./snake
 * 
 * CONTROLS:
 *   W - Up
 *   A - Left
 *   S - Down
 *   D - Right
 *   Q - Quit
 * 
 * GAME LOOP ARCHITECTURE:
 *   1. Input: Captures non-blocking keyboard input to update direction.
 *   2. Logic: Updates snake position, checks collisions, handles food.
 *   3. Render: Draws the game state to an internal buffer, then prints to stdout.
 *   4. Timing: Sleeps for a fixed duration to maintain frame rate.
 */

#define _POSIX_C_SOURCE 199309L // For nanosleep if needed, or just standard POSIX

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <fcntl.h>
#include <time.h>
#include <sys/select.h>
#include <sys/ioctl.h>

/* --- CONSTANTS & CONFIGURATION --- */
#define COLS 40
#define ROWS 20
#define DELAY_MS 100

// ASCII Characters
#define CHAR_SNAKE_HEAD 'O'
#define CHAR_SNAKE_BODY 'o'
#define CHAR_FOOD       '*'
#define CHAR_WALL       '#'
#define CHAR_EMPTY      ' '

// Input Keys
#define KEY_UP    'w'
#define KEY_LEFT  'a'
#define KEY_DOWN  's'
#define KEY_RIGHT 'd'
#define KEY_QUIT  'q'

/* --- DATA STRUCTURES --- */
typedef struct {
    int x;
    int y;
} Point;

typedef enum {
    DIR_UP,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT
} Direction;

typedef struct {
    Point body[COLS * ROWS];
    int length;
    Direction dir;
} Snake;

typedef struct {
    Point food;
    int score;
    int gameOver;
    int width;
    int height;
} GameState;

/* --- GLOBAL STATE (Minimal) --- */
struct termios orig_termios;
int raw_mode_enabled = 0;

/* --- TERMINAL HANDLING --- */

/**
 * Resets terminal settings to original state on exit.
 */
void disableRawMode() {
    if (raw_mode_enabled) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
        // Show cursor again
        printf("\033[?25h");
        raw_mode_enabled = 0;
    }
}

/**
 * Enables raw mode for non-blocking input and no echo.
 */
void enableRawMode() {
    if (tcgetattr(STDIN_FILENO, &orig_termios) == -1) {
        perror("tcgetattr");
        exit(1);
    }
    atexit(disableRawMode);

    struct termios raw = orig_termios;
    // Disable flags:
    // ECHO: Don't print key presses
    // ICANON: Read byte-by-byte (non-canonical)
    // ISIG: Disable Ctrl-C/Z signals (optional, we keep them for safety or handle manually)
    // IEXTEN: Disable Ctrl-V
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN); 
    
    // ICRNL: Fix Ctrl-M to 13 (Enter)
    // IXON: Disable Ctrl-S/Q flow control
    raw.c_iflag &= ~(ICRNL | IXON); 
    
    // OPOST: Turn off output processing (newlines)
    // We might want to keep OPOST for \n to \r\n translation convenience, 
    // but for a game full control is better. We'll handle \r\n manually if needed.
    // actually, let's keep OPOST on for simplicity in printf, 
    // or just use raw.c_oflag &= ~(OPOST); and print \r\n.
    // Let's stick to standard behavior for printf:
    // raw.c_oflag &= ~(OPOST);

    // VMIN=0, VTIME=0 -> Non-blocking read
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
        perror("tcsetattr");
        exit(1);
    }
    
    // Hide cursor
    printf("\033[?25l");
    raw_mode_enabled = 1;
}

/**
 * Checks if a key has been pressed.
 * Returns 1 if key waiting, 0 otherwise.
 */
int kbhit() {
    struct timeval tv = {0L, 0L};
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    return select(STDIN_FILENO + 1, &fds, NULL, NULL, &tv);
}

/**
 * Reads a single character from stdin.
 * Returns 0 if no key pressed (non-blocking).
 */
char getKey() {
    char c = 0;
    if (read(STDIN_FILENO, &c, 1) == 1) {
        return c;
    }
    return 0;
}

/* --- GAME LOGIC --- */

void initGame(Game *game, Snake *snake) {
    game->width = COLS;
    game->height = ROWS;
    game->score = 0;
    game->gameOver = 0;

    // Initialize Snake in the middle
    snake->length = 3;
    snake->dir = DIR_RIGHT;
    int startX = COLS / 2;
    int startY = ROWS / 2;
    
    for (int i = 0; i < snake->length; i++) {
        snake->body[i].x = startX - i;
        snake->body[i].y = startY;
    }

    // Place first food
    // Simple random placement, ensuring not on snake
    // For simplicity in this version, we just pick random until valid
    // In a full game, we'd check collision with snake.
    game->food.x = (rand() % (COLS - 2)) + 1;
    game->food.y = (rand() % (ROWS - 2)) + 1;
}

void spawnFood(Game *game, Snake *snake) {
    int valid = 0;
    while (!valid) {
        valid = 1;
        game->food.x = (rand() % (COLS - 2)) + 1;
        game->food.y = (rand() % (ROWS - 2)) + 1;

        for (int i = 0; i < snake->length; i++) {
            if (snake->body[i].x == game->food.x && snake->body[i].y == game->food.y) {
                valid = 0;
                break;
            }
        }
    }
}

void processInput(Snake *snake, int *quit) {
    char key = getKey();
    
    if (key == 0) return;

    // Convert to lowercase
    if (key >= 'A' && key <= 'Z') key += 32;

    switch (key) {
        case KEY_UP:
            if (snake->dir != DIR_DOWN) snake->dir = DIR_UP;
            break;
        case KEY_DOWN:
            if (snake->dir != DIR_UP) snake->dir = DIR_DOWN;
            break;
        case KEY_LEFT:
            if (snake->dir != DIR_RIGHT) snake->dir = DIR_LEFT;
            break;
        case KEY_RIGHT:
            if (snake->dir != DIR_LEFT) snake->dir = DIR_RIGHT;
            break;
        case KEY_QUIT:
            *quit = 1;
            break;
    }
}

void update(Game *game, Snake *snake) {
    // Calculate new head position
    Point newHead = snake->body[0];
    switch (snake->dir) {
        case DIR_UP:    newHead.y--; break;
        case DIR_DOWN:  newHead.y++; break;
        case DIR_LEFT:  newHead.x--; break;
        case DIR_RIGHT: newHead.x++; break;
    }

    // Check Wall Collision
    if (newHead.x <= 0 || newHead.x >= game->width - 1 ||
        newHead.y <= 0 || newHead.y >= game->height - 1) {
        game->gameOver = 1;
        return;
    }

    // Check Self Collision
    for (int i = 0; i < snake->length; i++) {
        if (newHead.x == snake->body[i].x && newHead.y == snake->body[i].y) {
            game->gameOver = 1;
            return;
        }
    }

    // Move Snake
    // Shift body segments
    for (int i = snake->length; i > 0; i--) {
        snake->body[i] = snake->body[i-1];
    }
    snake->body[0] = newHead;

    // Check Food Collision
    if (newHead.x == game->food.x && newHead.y == game->food.y) {
        game->score += 10;
        snake->length++;
        spawnFood(game, snake);
    } else {
        // If didn't eat, tail remains same length (already shifted above, 
        // but we need to effectively remove the last segment logic if we just shifted... 
        // Wait, standard logic is:
        // If eat: Add head, keep tail.
        // If not eat: Add head, remove tail.
        // My shift above (i > 0) moved 0->1, 1->2...
        // So body[0] is new. body[length] is the old tail if we incremented length.
        // If we didn't eat, we just don't increment length, so the effective body is 0..length-1.
        // The data at snake->body[snake->length] is garbage/old tail.
    }
}

/* --- RENDERING --- */

void render(Game *game, Snake *snake) {
    // Use a buffer to construct the frame string to avoid flickering
    // Size: (COLS + newline) * ROWS + null terminator + ANSI codes
    char buffer[ROWS * (COLS + 5) + 100]; 
    int pos = 0;

    // Move cursor to home (top-left)
    pos += sprintf(&buffer[pos], "\033[H"); 

    // Build the grid
    for (int y = 0; y < ROWS; y++) {
        for (int x = 0; x < COLS; x++) {
            char ch = CHAR_EMPTY;

            // Walls
            if (x == 0 || x == COLS - 1 || y == 0 || y == ROWS - 1) {
                ch = CHAR_WALL;
            } else if (x == game->food.x && y == game->food.y) {
                ch = CHAR_FOOD;
            } else {
                // Check snake
                for (int i = 0; i < snake->length; i++) {
                    if (snake->body[i].x == x && snake->body[i].y == y) {
                        if (i == 0) ch = CHAR_SNAKE_HEAD;
                        else ch = CHAR_SNAKE_BODY;
                        break;
                    }
                }
            }
            buffer[pos++] = ch;
        }
        buffer[pos++] = '\n'; // Newline at end of row
    }

    // Add stats
    pos += sprintf(&buffer[pos], "Score: %d  |  Controls: W A S D  |  Quit: Q\n", game->score);
    
    // Write to stdout in one go
    write(STDOUT_FILENO, buffer, pos);
}

/* --- MAIN --- */

int main() {
    srand(time(NULL));

    Game game;
    Snake snake;
    int quit = 0;

    // Clean screen initially
    printf("\033[2J");

    enableRawMode();
    initGame(&game, &snake);

    // Main Loop
    while (!game.gameOver && !quit) {
        processInput(&snake, &quit);
        update(&game, &snake);
        render(&game, &snake);
        
        // Frame pacing
        usleep(DELAY_MS * 1000);
    }

    disableRawMode();

    printf("\nGame Over! Final Score: %d\n", game.score);
    
    return 0;
}
