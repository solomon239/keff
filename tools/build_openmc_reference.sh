set -e
dest="${1:-/tmp/openmc}"
if [ ! -d "$dest/.git" ]; then
  git clone --depth 1 https://github.com/openmc-dev/openmc.git "$dest"
fi
cd "$dest"
git submodule update --init --depth 1 || true
mkdir -p build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DOPENMC_USE_OPENMP=on -DOPENMC_USE_MPI=off -DOPENMC_USE_DAGMC=off -DOPENMC_USE_LIBMESH=off -DOPENMC_BUILD_TESTS=off
make -j"$(nproc)"
echo "OpenMC reference executable: $dest/build/bin/openmc"
git -C "$dest" rev-parse HEAD
