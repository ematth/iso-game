#define GLFW_DLL
#define STB_IMAGE_IMPLEMENTATION
#include <GLFW/glfw3.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "stb_image.h"

// Window dimensions
#define WINDOW_WIDTH 1024
#define WINDOW_HEIGHT 768

// Isometric tile settings
#define TILE_WIDTH 64
#define TILE_HEIGHT 32
#define GRID_SIZE 20

// Character settings
#define CHAR_SPEED 2.0f
#define ANIMATION_FPS 8.0f
#define DIAGONAL_THRESHOLD 0.5f  // Threshold for diagonal detection (0.0 = only pure diagonals, 1.0 = always diagonal)
#define DIRECTION_OFFSET -1  // Offset to align sprite sheet direction order (adjust if directions are off)

// Attack frame ranges (14 frames total, split into 3 attacks)
#define ATTACK1_START_FRAME 0
#define ATTACK1_END_FRAME 4    // 5 frames (0-4)
#define ATTACK2_START_FRAME 5
#define ATTACK2_END_FRAME 9     // 5 frames (5-9)
#define ATTACK3_START_FRAME 10
#define ATTACK3_END_FRAME 13    // 4 frames (10-13)

// 8 directions: N, NE, E, SE, S, SW, W, NW
typedef enum {
    DIR_N = 0,
    DIR_NE = 1,
    DIR_E = 2,
    DIR_SE = 3,
    DIR_S = 4,
    DIR_SW = 5,
    DIR_W = 6,
    DIR_NW = 7
} Direction;

// Character state
typedef struct {
    float x, y;           // World position
    float target_x, target_y;  // Target position
    Direction direction;
    int is_moving;
    int is_attacking;
    int attack_cycle_index;  // 0=Attack1, 1=Attack2, 2=Attack3
    float anim_time;
    int current_frame;
} Character;

// Texture structure
typedef struct {
    unsigned int id;
    int width;
    int height;
    int frames_per_row;
    int frames_per_col;
} Texture;

// Global state
Character character;
Texture idle_texture;
Texture walk_texture;
Texture attack1_texture;
Texture runattack_texture;
double last_time = 0.0;
int right_mouse_held = 0;

// Forward declarations
void setup_opengl(GLFWwindow* window);
unsigned int load_texture(const char* path, int* width, int* height);
void render_isometric_grid(void);
void render_sprite(Texture* tex, float x, float y, int frame, float scale);
void update_character(double delta_time);
Direction calculate_direction(float dx, float dy);
void screen_to_world(float screen_x, float screen_y, float* world_x, float* world_y);
void world_to_screen(float world_x, float world_y, float* screen_x, float* screen_y);
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods);

// Setup OpenGL context and projection
void setup_opengl(GLFWwindow* window) {
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // VSync
    
    // Set up 2D orthographic projection
    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, width, height, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    
    // Enable blending for transparency
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    // Enable textures
    glEnable(GL_TEXTURE_2D);
}

// Load texture from file
unsigned int load_texture(const char* path, int* width, int* height) {
    int channels;
    unsigned char* data = stbi_load(path, width, height, &channels, 4);
    if (!data) {
        printf("Failed to load texture: %s\n", path);
        return 0;
    }
    
    unsigned int texture_id;
    glGenTextures(1, &texture_id);
    glBindTexture(GL_TEXTURE_2D, texture_id);
    
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, *width, *height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    
    stbi_image_free(data);
    return texture_id;
}

// Calculate direction from delta x, y using threshold-based approach
Direction calculate_direction(float dx, float dy) {
    float abs_dx = fabs(dx);
    float abs_dy = fabs(dy);
    
    // Calculate ratio to determine if movement is straight or diagonal
    // If both components are similar, it's diagonal
    // If one component dominates, it's straight
    float ratio;
    if (abs_dx > abs_dy) {
        ratio = abs_dy / abs_dx;  // How much y relative to x
    } else if (abs_dy > 0.0f) {
        ratio = abs_dx / abs_dy;  // How much x relative to y
    } else {
        // No movement
        return character.direction;  // Keep current direction
    }
    
    // Use threshold to determine if diagonal or straight
    int is_diagonal = (ratio > DIAGONAL_THRESHOLD);
    
    // Determine direction based on signs and whether it's diagonal
    if (is_diagonal) {
        // Diagonal movement
        if (dx > 0 && dy > 0) return DIR_SE;   // Down-Right
        else if (dx > 0 && dy < 0) return DIR_NE;  // Up-Right
        else if (dx < 0 && dy > 0) return DIR_SW;  // Down-Left
        else return DIR_NW;  // Up-Left (dx < 0 && dy < 0)
    } else {
        // Straight movement (one axis dominates)
        if (abs_dx > abs_dy) {
            // Horizontal movement dominates
            return (dx > 0) ? DIR_E : DIR_W;
        } else {
            // Vertical movement dominates
            return (dy > 0) ? DIR_S : DIR_N;
        }
    }
}

// Convert screen coordinates to isometric world coordinates
void screen_to_world(float screen_x, float screen_y, float* world_x, float* world_y) {
    int width, height;
    GLFWwindow* window = glfwGetCurrentContext();
    glfwGetFramebufferSize(window, &width, &height);
    
    // Center the view (camera is centered on character)
    float center_x = width / 2.0f;
    float center_y = height / 2.0f;
    
    // Convert to isometric coordinates relative to screen center
    float iso_x = screen_x - center_x;
    float iso_y = screen_y - center_y;
    
    // Convert to world coordinates relative to character position
    float rel_world_x = (iso_x + iso_y * 2.0f) / TILE_WIDTH;
    float rel_world_y = (iso_y * 2.0f - iso_x) / TILE_WIDTH;
    
    // Add character position to get absolute world coordinates
    *world_x = character.x + rel_world_x;
    *world_y = character.y + rel_world_y;
}

// Convert world coordinates to screen coordinates
void world_to_screen(float world_x, float world_y, float* screen_x, float* screen_y) {
    int width, height;
    GLFWwindow* window = glfwGetCurrentContext();
    glfwGetFramebufferSize(window, &width, &height);
    
    float center_x = width / 2.0f;
    float center_y = height / 2.0f;
    
    // Calculate world position relative to character (camera position)
    float rel_world_x = world_x - character.x;
    float rel_world_y = world_y - character.y;
    
    // Isometric projection relative to character position
    *screen_x = center_x + (rel_world_x - rel_world_y) * (TILE_WIDTH / 2.0f);
    *screen_y = center_y + (rel_world_x + rel_world_y) * (TILE_HEIGHT / 2.0f);
}

// Mouse button callback
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods) {
    if (button == GLFW_MOUSE_BUTTON_RIGHT) {
        if (action == GLFW_PRESS) {
            right_mouse_held = 1;
            double xpos, ypos;
            glfwGetCursorPos(window, &xpos, &ypos);
            
            float world_x, world_y;
            screen_to_world((float)xpos, (float)ypos, &world_x, &world_y);
            
            character.target_x = world_x;
            character.target_y = world_y;
            character.is_moving = 1;
            
            float dx = character.target_x - character.x;
            float dy = character.target_y - character.y;
            character.direction = calculate_direction(dx, dy);
        } else if (action == GLFW_RELEASE) {
            right_mouse_held = 0;
        }
    }
}

// Mouse cursor position callback
void cursor_position_callback(GLFWwindow* window, double xpos, double ypos) {
    if (right_mouse_held) {
        float world_x, world_y;
        screen_to_world((float)xpos, (float)ypos, &world_x, &world_y);
        
        character.target_x = world_x;
        character.target_y = world_y;
        character.is_moving = 1;
        
        float dx = character.target_x - character.x;
        float dy = character.target_y - character.y;
        character.direction = calculate_direction(dx, dy);
    }
}

// Keyboard callback
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    if (key == GLFW_KEY_F && action == GLFW_PRESS) {
        // Only start attack if not already attacking
        if (!character.is_attacking) {
            character.is_attacking = 1;
            character.anim_time = 0.0f;  // Reset animation when starting attack
            character.current_frame = 0;  // Start from first frame
        }
    }
}

// Update character position and animation
void update_character(double delta_time) {
    if (character.is_moving) {
        float dx = character.target_x - character.x;
        float dy = character.target_y - character.y;
        float distance = sqrt(dx * dx + dy * dy);
        
        if (distance < 0.1f) {
            character.x = character.target_x;
            character.y = character.target_y;
            character.is_moving = 0;
        } else {
            float move_dist = CHAR_SPEED * delta_time;
            if (move_dist > distance) {
                character.x = character.target_x;
                character.y = character.target_y;
                character.is_moving = 0;
            } else {
                character.x += (dx / distance) * move_dist;
                character.y += (dy / distance) * move_dist;
                
                // Update direction while moving (unless attacking, keep current direction)
                if (!character.is_attacking) {
                    character.direction = calculate_direction(dx, dy);
                }
            }
        }
    }
    
    // Update animation
    if (character.is_attacking) {
        character.anim_time += delta_time;
        
        // Select attack texture and frame range based on cycle index
        Texture* attack_tex = character.is_moving ? &runattack_texture : &attack1_texture;
        
        // Determine frame range for current attack cycle
        int start_frame, end_frame;
        if (character.attack_cycle_index == 0) {
            start_frame = ATTACK1_START_FRAME;
            end_frame = ATTACK1_END_FRAME;
        } else if (character.attack_cycle_index == 1) {
            start_frame = ATTACK2_START_FRAME;
            end_frame = ATTACK2_END_FRAME;
        } else {
            start_frame = ATTACK3_START_FRAME;
            end_frame = ATTACK3_END_FRAME;
        }
        
        int attack_frames = end_frame - start_frame + 1;
        int frame = (int)(character.anim_time * ANIMATION_FPS);
        character.current_frame = start_frame + frame;
        
        // Stop attack when animation completes and cycle to next attack
        if (frame >= attack_frames) {
            character.is_attacking = 0;
            character.anim_time = 0.0f;
            character.current_frame = 0;
            // Cycle to next attack (0->1->2->0)
            character.attack_cycle_index = (character.attack_cycle_index + 1) % 3;
        }
    } else if (character.is_moving) {
        character.anim_time += delta_time;
        // frames_per_row is the number of animation frames (columns)
        character.current_frame = ((int)(character.anim_time * ANIMATION_FPS)) % walk_texture.frames_per_row;
    } else {
        character.anim_time += delta_time;
        character.current_frame = ((int)(character.anim_time * ANIMATION_FPS)) % idle_texture.frames_per_row;
    }
}

// Render isometric checkerboard grid
void render_isometric_grid(void) {
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    
    // Render grid centered on character position
    int char_tile_x = (int)floor(character.x);
    int char_tile_y = (int)floor(character.y);
    
    for (int i = -GRID_SIZE; i < GRID_SIZE; i++) {
        for (int j = -GRID_SIZE; j < GRID_SIZE; j++) {
            float world_x = (float)(char_tile_x + i);
            float world_y = (float)(char_tile_y + j);
            
            float screen_x, screen_y;
            world_to_screen(world_x, world_y, &screen_x, &screen_y);
            
            // Determine tile color (checkerboard pattern) based on world coordinates
            int tile_color = ((char_tile_x + i + char_tile_y + j) % 2 == 0) ? 1 : 0;
            
            if (tile_color) {
                glColor3f(0.3f, 0.3f, 0.3f); // Dark gray
            } else {
                glColor3f(0.5f, 0.5f, 0.5f); // Light gray
            }
            
            // Draw diamond-shaped tile
            float half_w = TILE_WIDTH / 2.0f;
            float half_h = TILE_HEIGHT / 2.0f;
            
            glVertex2f(screen_x, screen_y - half_h);
            glVertex2f(screen_x + half_w, screen_y);
            glVertex2f(screen_x, screen_y + half_h);
            glVertex2f(screen_x - half_w, screen_y);
        }
    }
    
    glEnd();
    glEnable(GL_TEXTURE_2D);
    glColor3f(1.0f, 1.0f, 1.0f);
}

// Render sprite at position
void render_sprite(Texture* tex, float x, float y, int frame, float scale) {
    if (tex->id == 0) return;
    
    float screen_x, screen_y;
    world_to_screen(x, y, &screen_x, &screen_y);
    
    // Calculate frame position in sprite sheet
    int frame_x = frame % tex->frames_per_row;
    int frame_y = frame / tex->frames_per_row;
    
    float frame_width = (float)tex->width / tex->frames_per_row;
    float frame_height = (float)tex->height / tex->frames_per_col;
    
    // Character is in top-right of each cell, but attacks extend to the left
    // Adjust texture coordinates to sample the character area including left extension
    float char_width_ratio = 1.0f;   // Use full cell width to include left attack extension
    float char_height_ratio = 0.8f;  // Character height as ratio of cell height
    float char_x_offset = 0.0f;  // Start from left edge to include full width
    float char_y_offset = 0.0f;  // Start from top
    
    float u1 = ((float)frame_x + char_x_offset) / tex->frames_per_row;
    float v1 = ((float)frame_y + char_y_offset) / tex->frames_per_col;
    float u2 = ((float)frame_x + char_x_offset + char_width_ratio) / tex->frames_per_row;
    float v2 = ((float)frame_y + char_y_offset + char_height_ratio) / tex->frames_per_col;
    
    glBindTexture(GL_TEXTURE_2D, tex->id);
    glColor3f(1.0f, 1.0f, 1.0f);
    
    // Calculate actual sprite size (only the character portion)
    float sprite_w = frame_width * char_width_ratio * scale;
    float sprite_h = frame_height * char_height_ratio * scale;
    
    // Adjustable offset variables - modify these to center the character
    float sprite_offset_x = 35.0f;  // Adjust X offset (positive = right, negative = left)
    float sprite_offset_y = 30.0f;  // Adjust Y offset (positive = down, negative = up)
    
    // Position quad with offset
    float quad_left = screen_x - sprite_w/2 + sprite_offset_x;
    float quad_top = screen_y - sprite_h + sprite_offset_y;
    float quad_right = quad_left + sprite_w;
    float quad_bottom = quad_top + sprite_h;
    
    glBegin(GL_QUADS);
    glTexCoord2f(u1, v1); glVertex2f(quad_left, quad_top);
    glTexCoord2f(u2, v1); glVertex2f(quad_right, quad_top);
    glTexCoord2f(u2, v2); glVertex2f(quad_right, quad_bottom);
    glTexCoord2f(u1, v2); glVertex2f(quad_left, quad_bottom);
    glEnd();
}

int main(void) {
    GLFWwindow* window;
    
    if (!glfwInit())
        return -1;
    
    // Create window with OpenGL context
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Isometric Game", NULL, NULL);
    
    if (!window) {
        glfwTerminate();
        return -1;
    }
    
    setup_opengl(window);
    
    // Set input callbacks
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetCursorPosCallback(window, cursor_position_callback);
    glfwSetKeyCallback(window, key_callback);
    
    // Initialize character
    character.x = 0.0f;
    character.y = 0.0f;
    character.target_x = 0.0f;
    character.target_y = 0.0f;
    character.direction = DIR_S;
    character.is_moving = 0;
    character.is_attacking = 0;
    character.attack_cycle_index = 0;  // Start with Attack1
    character.anim_time = 0.0f;
    character.current_frame = 0;
    
    // Load textures
    int idle_w, idle_h, walk_w, walk_h;
    idle_texture.id = load_texture("sprites/char_2/Idle.png", &idle_w, &idle_h);
    idle_texture.width = idle_w;
    idle_texture.height = idle_h;
    // Sprite sheet layout: 8 rows (directions) x 14 columns (frames per direction)
    idle_texture.frames_per_row = 14;  // columns = frames
    idle_texture.frames_per_col = 8;   // rows = directions
    
    walk_texture.id = load_texture("sprites/char_2/Walk.png", &walk_w, &walk_h);
    walk_texture.width = walk_w;
    walk_texture.height = walk_h;
    walk_texture.frames_per_row = 14;  // columns = frames
    walk_texture.frames_per_col = 8;   // rows = directions
    
    int attack1_w, attack1_h, runattack_w, runattack_h;
    attack1_texture.id = load_texture("sprites/char_2/Attack1.png", &attack1_w, &attack1_h);
    attack1_texture.width = attack1_w;
    attack1_texture.height = attack1_h;
    attack1_texture.frames_per_row = 14;  // columns = frames
    attack1_texture.frames_per_col = 8;   // rows = directions
    
    runattack_texture.id = load_texture("sprites/char_2/RunAttack.png", &runattack_w, &runattack_h);
    runattack_texture.width = runattack_w;
    runattack_texture.height = runattack_h;
    runattack_texture.frames_per_row = 14;  // columns = frames
    runattack_texture.frames_per_col = 8;   // rows = directions
    
    if (idle_texture.id == 0 || walk_texture.id == 0 || attack1_texture.id == 0 || runattack_texture.id == 0) {
        printf("Failed to load sprite textures!\n");
        glfwTerminate();
        return -1;
    }
    
    printf("Loaded textures - Idle: %dx%d, Walk: %dx%d, Attack1: %dx%d, RunAttack: %dx%d\n", 
           idle_w, idle_h, walk_w, walk_h, attack1_w, attack1_h, runattack_w, runattack_h);
    
    last_time = glfwGetTime();
    
    // Main loop
    while (!glfwWindowShouldClose(window)) {
        double current_time = glfwGetTime();
        double delta_time = current_time - last_time;
        last_time = current_time;
        
        // Update
        update_character(delta_time);
        
        // Render
        glClear(GL_COLOR_BUFFER_BIT);
        
        render_isometric_grid();
        
        // Render character
        Texture* current_tex;
        if (character.is_attacking) {
            // Use Attack1.png when idle, RunAttack.png when moving
            current_tex = character.is_moving ? &runattack_texture : &attack1_texture;
        } else {
            current_tex = character.is_moving ? &walk_texture : &idle_texture;
        }
        // Sprite sheet layout: 8 rows (directions) x 14 columns (frames)
        // Apply direction offset to align with sprite sheet order
        int sprite_direction = (character.direction + DIRECTION_OFFSET) % 8;
        // Frame index = (direction * frames_per_row) + animation_frame
        int frame = sprite_direction * current_tex->frames_per_row + character.current_frame;
        render_sprite(current_tex, character.x, character.y, frame, 1.5f);
        
        glfwSwapBuffers(window);
        glfwPollEvents();
    }
    
    // Cleanup
    glDeleteTextures(1, &idle_texture.id);
    glDeleteTextures(1, &walk_texture.id);
    glDeleteTextures(1, &attack1_texture.id);
    glDeleteTextures(1, &runattack_texture.id);
    
    glfwTerminate();
    return 0;
}
