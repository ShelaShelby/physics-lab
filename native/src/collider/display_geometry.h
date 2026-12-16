#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>
#include "collider/lab.h"
#include "collider/pdg.h"

namespace collider {
// The dash intervals are display conventions in metres along the sampled
// path. Reuse them for picking so gaps stay empty even under magnification.
template<class Emit>
void trackPieces(const Track& track,const std::vector<V3>& pts,Emit emit) {
    const bool nu=kind(track.id)==Kind::Neutrino;
    const double period=nu?.14:.24,on=nu?.035:.16;
    double distance=0;
    for (std::size_t j=1;j<pts.size();++j) {
        const V3 a=pts[j-1],b=pts[j];
        const double len=(b-a).norm();
        if (len<=0) continue;
        if (track.charge) emit(a,b);
        else {
            for (double k=std::floor(distance/period)*period;k<distance+len;k+=period) {
                const double u=std::max(0.,k-distance),v=std::min(len,k+on-distance);
                if (v>u) emit(a+(b-a)*(u/len),a+(b-a)*(v/len));
            }
            distance+=len;
        }
    }
}

template<class Emit>
void towerFaces(const Tower& t,Emit emit) {
    const V3 u=t.u*t.half,v=t.v*t.half;
    const V3 p[4]={u+v,v-u,(u+v)*-1.,u-v};
    for (int j=0;j<4;++j)
        emit(t.base+p[j],t.tip+p[j],t.tip+p[(j+1)%4],t.base+p[(j+1)%4],true);
    for (V3 o : {t.base,t.tip}) emit(o+p[0],o+p[1],o+p[2],o+p[3],false);
}
} // namespace collider
