set -eu
cd "$(dirname "$0")"
out=${1:-../dist/native}
mkdir -p "$out"
src=$(pwd)
(cd "$out" && python3 -B "$src/../weapons/finishes.py")
renderer=${OPENBHD_RENDERER:-../../OpenBHD-Renderer}
cxx=${CXX:-g++}
flags="-std=c++17 -O2 -pthread -ffp-contract=off -Wall -Wextra -fPIE -fstack-protector-strong -D_FORTIFY_SOURCE=2"
obj=../dist/native/linux-objects
mkdir -p "$obj"
pkg-config --atleast-version=3.2 sdl3
make -s -r -j "${JOBS:-4}" -f check.mk out="$obj" CXX="$cxx" CXXFLAGS="$flags" \
    "$obj/scene.o" "$obj/runtime.o" "$obj/events.o" "$obj/wac.o" \
    "$obj/routes.o" "$obj/world.o" "$obj/landscape.o"
set -- -DBHD_SDL3
if [ -f "$renderer/src/native/geometry.cpp" ] && [ "${BHD_VULKAN:-auto}" != 0 ];then
    sh "$renderer/tools/native_shaders.sh" "$obj"
    set -- "$@" -DBHD_VULKAN -I"$obj" -I"$renderer/src/native" "$renderer/src/native/presenter.cpp" "$renderer/src/native/geometry.cpp"
elif [ "${BHD_VULKAN:-auto}" = 1 ];then
    echo 'Update OpenBHD-Renderer and set OPENBHD_RENDERER to its checkout containing src/native/geometry.cpp.' >&2
    exit 1
fi
# shellcheck disable=SC2046,SC2086
"$cxx" $flags "$@" main.cpp linux_view.cpp "$obj"/*.o $(pkg-config --cflags --libs sdl3) \
    -pie -Wl,-z,relro,-z,now -o "$out/BHD64"
