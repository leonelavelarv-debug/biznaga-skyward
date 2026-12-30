// Lo justo de SDL2 para ejecutar plataforma/runtime/ss_pad.inc sin ventana ni mando.
// El reloj y el estado del mando los pone la prueba.
#pragma once
#include <cstdint>
#include <mutex>
using Uint8 = uint8_t; using Uint32 = uint32_t; using Sint16 = int16_t;
enum SDL_GameControllerButton { SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_GUIDE, SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_LEFTSTICK,
    SDL_CONTROLLER_BUTTON_RIGHTSTICK, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
    SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT };
enum SDL_GameControllerAxis { SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX,
    SDL_CONTROLLER_AXIS_RIGHTY, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT };
enum { SDL_QUIT = 0x100, SDL_WINDOWEVENT = 0x200, SDL_CONTROLLERAXISMOTION = 0x650, SDL_CONTROLLERBUTTONDOWN,
    SDL_CONTROLLERBUTTONUP, SDL_CONTROLLERDEVICEADDED, SDL_CONTROLLERDEVICEREMOVED };
enum { SDL_WINDOWEVENT_FOCUS_LOST = 13 };
struct SDL_Event {
    Uint32 type = 0;
    struct { Uint32 timestamp = 0; } common;
    struct { int which = 0; Uint8 button = 0; } cbutton;
    struct { int which = 0; Uint8 axis = 0; Sint16 value = 0; } caxis;
    struct { int which = 0; } cdevice;
    struct { Uint8 event = 0; } window;
};
struct SDL_GameController { bool boton[15]{}; Sint16 eje[6]{}; int id = 0; };
enum SDL_Scancode { SDL_SCANCODE_A, SDL_SCANCODE_C, SDL_SCANCODE_D, SDL_SCANCODE_E, SDL_SCANCODE_F, SDL_SCANCODE_H, SDL_SCANCODE_I,
    SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L, SDL_SCANCODE_Q, SDL_SCANCODE_S, SDL_SCANCODE_V, SDL_SCANCODE_W, SDL_SCANCODE_X,
    SDL_SCANCODE_Z, SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_4,
    SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_8, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_LEFT,
    SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, TECLAS };
inline Uint32 reloj = 1000;
inline Uint8 teclas[TECLAS]{};
inline int salidas = 0;
inline Uint32 SDL_GetTicks() { return reloj; }
inline Uint8 SDL_GameControllerGetButton(SDL_GameController* p, SDL_GameControllerButton b) { return p->boton[b]; }
inline Sint16 SDL_GameControllerGetAxis(SDL_GameController* p, SDL_GameControllerAxis a) { return p->eje[a]; }
inline const Uint8* SDL_GetKeyboardState(int* n) { *n = TECLAS; return teclas; }
inline int SDL_PushEvent(SDL_Event* e) { if (e->type == SDL_QUIT) salidas++; return 1; }
#define SDL_Log(...) (std::fprintf(stderr, __VA_ARGS__), std::fputc('\n', stderr))
