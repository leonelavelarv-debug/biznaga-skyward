# Qué hace cada función

`bash scripts/identificar.sh SOUE01` (en WSL) dice en qué se va el hilo del juego y qué hace cada función, tenga nombre
o no. Usa el último `launcher.log` que trajiste. Con direcciones detrás, solo esas: `… SOUE01 803B7FB0`.

Los nombres son del estudio público del juego ([zeldaret/ss](https://github.com/zeldaret/ss)): unas 77 000 funciones, de
las que 29 000 no tienen. De todas se sabe el archivo. Lo que falta lo deduce del código de tu disco: el puesto en la tabla
de métodos de su clase, otra función idéntica con nombre, los textos de los estados, a quién llama y qué forma tiene.

- `salida-identificar/funciones.txt`: el tiempo por partes del juego y las funciones que más gastan.
- `salida-identificar/sin_nombre.tsv`: todas las que no tienen nombre, para abrir como tabla.

Son deducciones. La seguridad de cada una va al lado, y al principio dice cuántas acierta a ciegas entre las que sí tienen
nombre. Los dos archivos salen de tu disco: no se suben a GitHub. Se prueba con `scripts/probar_identificar.sh`.

## El hilo del juego con la 0.1.10

| Parte | Tiempo |
|---|---|
| Modelos y animación | 13,6 % |
| Motor de la consola: sonido, sistema, cola gráfica | 8,7 % |
| HUD y menús | 8,4 % |
| Cuentas de matrices y vectores | 8,2 % |
| Gráficos (GX) | 6,8 % |
| Rutinas de Pitaya | 6,6 % |
| Colisiones | 6,4 % |
| Recorrer la lista de actores | 5,9 % |
| Sonido | 5,7 % |
| Llamadas a métodos (salto por puntero de Pitaya) | 3,1 % |
