.RECIPEPREFIX = >
FONT ?= /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
muxfiles: src/main.cpp src/ops.hpp
> $(CXX) -std=c++17 -O2 -Wall $$(sdl2-config --cflags) $< -o $@ $$(sdl2-config --libs) -lSDL2_ttf -lSDL2_image -pthread -static-libstdc++
test:
> $(CXX) -std=c++17 -pthread tests/test_ops.cpp -o /tmp/test_ops && /tmp/test_ops
package: muxfiles
> rm -rf dist && mkdir -p dist/MuxFiles/assets
> cp muxfiles mux_launch.sh README.md dist/MuxFiles/
> cp $(FONT) dist/MuxFiles/assets/font.ttf
> cp /usr/share/doc/fonts-dejavu-core/copyright dist/MuxFiles/assets/FONT-LICENSE
> chmod +x dist/MuxFiles/muxfiles dist/MuxFiles/mux_launch.sh
> cd dist && zip -qr MuxFiles.muxapp MuxFiles && sha256sum MuxFiles.muxapp > MuxFiles.muxapp.sha256
