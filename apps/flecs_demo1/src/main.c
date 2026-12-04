#include <gfx/gfx_backend_sdlgpu.h>
#include "../../demo1/src/gfx_triangle_shaders.h"

#include <SDL3/SDL.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <flecs.h>
#include "Gfx.h"



int main(int argc, char **argv)
{
	ecs_world_t *world = ecs_init_w_args(argc, argv);
	ECS_IMPORT(world, Gfx);

	unsigned long frame_limit = 0;
	if (argc == 3 && strcmp(argv[1], "--frames") == 0) {
		char *end;
		errno       = 0;
		frame_limit = strtoul(argv[2], &end, 10);
		if (errno || argv[2][0] == '-' || end == argv[2] || *end || !frame_limit) {
			fprintf(stderr, "invalid frame count: %s\n", argv[2]);
			return 1;
		}
	} else if (argc != 1) {
		fprintf(stderr, "usage: %s [--frames count]\n", argv[0]);
		return 1;
	}
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		fprintf(stderr, "SDL initialization failed: %s\n", SDL_GetError());
		return 1;
	}

	bool running = true;
	while (running) {
		SDL_Event event;
		while (SDL_PollEvent(&event))
			if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
				running = false;
		if (!running)
			break;
	}
	SDL_Quit();
	ecs_fini(world);
	return 0;
}
