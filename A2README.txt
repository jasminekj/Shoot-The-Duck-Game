How to Compile

The program is a single-file C++ project using OpenGL + GLUT.
To compile it, please navigate to the folder containing main.cpp and run:

macOS (Apple clang)
clang++ main.cpp -o main -framework OpenGL -framework GLUT -std=c++14 -lm

Linux (FreeGLUT)
g++ main.cpp -o main -lGL -lGLU -lglut -std=c++14 -lm

Windows (FreeGLUT / MinGW)
g++ main.cpp -o main -lfreeglut -lopengl32 -lglu32 -std=c++14


This assignment does not require any additional libraries, headers, or project files — only main.cpp.

How to Run

After compiling, run:

macOS / Linux:
./main

Windows:
main.exe


The program should open a GLUT window immediately upon execution.


The program includes fully animated ducks on both tracks, correct bullseye rendering, proper booth and ground textures, full gun movement and aiming, bullet firing with collision detection, individual duck flipping with a sound effect on hit, and bullets disappearing when they miss and reach the back of the booth.