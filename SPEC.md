# Project ISO

### Goal

- An isometric-view game where the player moves around using right click, and the camera can be separately moved from the player. These controls are akin to League of Legends, where the camera is independent of the character being moved.

### Initial Plan

- A C++ application, using OpenGL, to render a window, display sprites, and update the window when the user inputs controls (to move their character)

- Render an isometric checkerboard pattern (to demonstrate movement on an infinite plane)

- Render animations from the character as controls are inputted:

    - Use char_2 sprite sheets: `Idle.png` for standing still, `Walk.png` for movement, in 8 directions.

    - Right click in the window, at a location, to move the character to that position. Assume the usual cardinal directions if the resulting movement is mainly in one direction. Use diagonal directions if the result movement is equally in two directions. 

### Compiling 

gcc -o iso iso.c -I ./glfw/include ./glfw/lib-mingw-w64/libglfw3.dll.a -lgdi32 -lopengl32 && ./iso