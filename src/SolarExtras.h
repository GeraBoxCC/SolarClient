#ifndef CC_SOLAREXTRAS_H
#define CC_SOLAREXTRAS_H
#include "Core.h"
/*
Funciones extra de SolarClient: caras de jugadores y modo de render 2.5D
*/
struct Bitmap;
struct Context2D;

/* Si el nombre se puede buscar en ClassiCube (letras, numeros, _ y .) */
cc_bool Faces_ValidName(const cc_string* name);
/* Devuelve la cara del jugador (https://classicube.net/face/NOMBRE.png) si ya se descargo, */
/*  o NULL si aun no esta. Si no estaba pedida, empieza a descargarla. */
struct Bitmap* Faces_Get(const cc_string* name);
/* Avanza las descargas de caras. Devuelve true si llego alguna cara nueva */
cc_bool Faces_Poll(void);
/* Dibuja una cara reducida/ampliada a size x size pixeles, con pixeles nitidos */
void Faces_Draw(struct Context2D* ctx, const struct Bitmap* face, int x, int y, int size);

/* Si el mundo se dibuja en 2.5D (como el Doom clasico) en vez de en 3D */
extern cc_bool Render25D_Enabled;
/* Dibuja el mundo en 2.5D. Reemplaza al dibujado normal del mundo en 3D */
void Render25D_Frame(float delta, float t);
#endif