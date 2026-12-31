#include <game/client/components/silt_surfaces.h>
#include <cassert>
int main() {
 const auto Images=SiltSurface::Generate();
 for(const auto &Image:Images) assert(Image.size()==size_t(SiltSurface::W*SiltSurface::H));
 for(int Index=1;Index<4;++Index) {
  assert((Images[Index][SiltSurface::pos(32,76)]>>24)==0);
  assert((Images[Index][SiltSurface::pos(472,312)]>>24)==255);
 }
 assert(Images[1][SiltSurface::pos(472,312)] != Images[2][SiltSurface::pos(472,312)]);
 assert(Images[2][SiltSurface::pos(472,312)] != Images[3][SiltSurface::pos(472,312)]);
}
