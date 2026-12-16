#include "collider/collider_view.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include "collider/pdg.h"
#include "collider/display_geometry.h"

namespace collider {

namespace {

using render::Color;

Color rgb(const app::Rgb& v, float a = 1.0f) { return {v.r, v.g, v.b, a}; }
Color hex(unsigned v, float a = 1.0f) { return {static_cast<float>((v >> 16) & 255) / 255.0f, static_cast<float>((v >> 8) & 255) / 255.0f, static_cast<float>(v & 255) / 255.0f, a}; }
}

render::Color particleColor(int id, const app::ThemeColors& c) {
    const bool L = c.light;
    switch (kind(id)) {                                                   // Okabe & Ito's colour-blind-safe set, a darker or lighter shade per theme
    case Kind::Electron: return L ? hex(0x0072B2) : hex(0x56B4E9);
    case Kind::Muon: return L ? hex(0xC0392B) : hex(0xFF8A65);
    case Kind::Tau: return L ? hex(0x7B4FA0) : hex(0xC3A3E8);
    case Kind::Photon: return L ? hex(0xA07800) : hex(0xF0E442);
    case Kind::ChargedHadron: return L ? hex(0x00805E) : hex(0x3CCF9E);
    case Kind::NeutralHadron: return L ? hex(0xB0508A) : hex(0xE4A0C8);
    case Kind::Neutrino: return rgb(c.muted, 0.9f);
    default: return rgb(c.fg);
    }
}

namespace {
constexpr int xy=1, rz=2, space=4, all=7;
int mask(View v) { return v==View::XY ? xy : v==View::RZ ? rz : space; }

// One indexed triple per glyph. The shader expands a segment or point in
// screen units. Its three depth samples have the glyph's mean depth.
struct Mesh {
    std::vector<float>& data;
    std::vector<int>& indices;
    void put(V3 a,V3 b,V3 c,double width,Color col,int views) {
        const int i=int(indices.size());
        indices.insert(indices.end(),{i,i+1,i+2});
        data.insert(data.end(),{float(a.x),float(a.y),float(a.z),float(width),col.r,col.g,col.b,col.a,
                                float(b.x),float(b.y),float(b.z),float(views),0,0,0,0,
                                float(c.x),float(c.y),float(c.z),0,0,0,0,0});
    }
    void dot(V3 a,double radius,Color col,int views=all) { put(a,a,a,-radius,col,views); }
    void line(V3 a,V3 b,double w,Color col,int views=all) {
        V3 u,v;
        if ((views&rz) && splitSeam(a,b,u,v)) {
            put(a,u,(a+u)*0.5,w,col,rz);
            put(v,b,(v+b)*0.5,w,col,rz);
            views &= ~rz;
        }
        if (views) put(a,b,(a+b)*0.5,w,col,views);
    }
    void quad(V3 a,V3 b,V3 c,V3 d,Color col,int views) {
        put(a,b,c,0,col,views); put(a,c,d,0,col,views);
    }
    void layer(Cyl inner,Cyl outer,Color col) {
        const double r=outer.r,h=outer.h;
        for (int sign : {-1,1}) {
            double y=sign*r,yi=sign*inner.r;
            line({0,y,-h},{0,y,h},1,col,rz);
            if (inner.r>0) {
                quad({0,yi,-h},{0,y,-h},{0,y,h},{0,yi,h},col.withAlpha(.12f),rz);
                line({0,yi,-inner.h},{0,yi,inner.h},1,col,rz);
            }
            for (double z : {-h,h}) {
                line({0,0,z},{0,y,z},1,col,rz);
                if (inner.r>0) {
                    const double zi=std::copysign(inner.h,z);
                    quad({0,0,zi},{0,yi,zi},{0,yi,z},{0,0,z},col.withAlpha(.12f),rz);
                    line({0,0,zi},{0,yi,zi},1,col,rz);
                }
            }
        }
        constexpr int n=192;
        auto at=[=](int i,double radius,double z) {
            double t=2*kPi*i/n;
            return V3{radius*std::cos(t),radius*std::sin(t),z};
        };
        for (int i=0;i<n;++i) {
            auto a=at(i,r,0),b=at(i+1,r,0);
            line(a,b,1,col,xy);
            if (inner.r>0) {
                auto u=at(i,inner.r,0),v=at(i+1,inner.r,0);
                quad(a,b,v,u,col.withAlpha(.13f),xy);
                line(u,v,1,col,xy);
            }
            for (double z : {-h,h}) line(at(i,r,z),at(i+1,r,z),1,col.withAlpha(.34f),space);
            if (i%24==0) line(at(i,r,-h),at(i,r,h),1,col.withAlpha(.24f),space);
            if (inner.r>0) {
                quad(at(i,r,-h),at(i+1,r,-h),at(i+1,r,h),at(i,r,h),col.withAlpha(.035f),space);
                for (double z : {-h,h}) line(at(i,inner.r,std::copysign(inner.h,z)),at(i+1,inner.r,std::copysign(inner.h,z)),1,col.withAlpha(.24f),space);
            }
        }
    }
    void tower(const Tower& t,Color col,bool selected) {
        towerFaces(t,[&](V3 a,V3 b,V3 c,V3 d,bool wall) {
            quad(a,b,c,d,col.withAlpha(col.a*(wall?.38f:.56f)),xy|space);
            if (selected && wall) line(a,b,1.8,col,xy|space);
        });
        // Longitudinal view uses the slice axis, avoiding faces across the seam.
        line(t.base,t.tip,selected?5:2,col,rz);
        dot((t.base+t.tip)*.5,selected?3:1.35,col,rz);
    }
};
void reference(render::Renderer2D& r,const Mesh& m,const Pane& pane,const Settings& s) {
    const auto p=pane.camera(s);
    struct Item { double x[3],y[3],z; const float* data; };
    std::vector<Item> parts;
    for (std::size_t i=0;i<m.data.size();i+=24) {
        auto q=m.data.data()+i;
        if (!(int(q[11])&mask(pane.view))) continue;
        Item item{};
        item.data=q;
        for (int j=0;j<3;++j) {
            auto a=q+j*8;
            double depth;
            p.toScreen({a[0],a[1],a[2]},item.x[j],item.y[j],depth);
            item.z+=depth;
        }
        parts.push_back(item);
    }
    if (pane.view==View::Space) std::stable_sort(parts.begin(),parts.end(),[](const Item& a,const Item& b){return a.z<b.z;});
    r.clip(pane.x,pane.y,pane.w,pane.h);
    for (const auto& t:parts) {
        auto a=t.data;
        Color col{a[4],a[5],a[6],a[7]};
        if (a[3]<0) r.disc(t.x[0],t.y[0],-a[3],col);
        else if (a[3]>0) r.line(t.x[0],t.y[0],t.x[1],t.y[1],a[3],col);
        else r.triangle(t.x[0],t.y[0],col,t.x[1],t.y[1],col,t.x[2],t.y[2],col);
    }
    r.clip();
}
}

void ColliderView::draw(render::Renderer2D& r,const Settings& s,const State& st,const Layout& l,const app::ThemeColors& c,bool gpu) {
    panes=l;
    Mesh mesh{vertices_,indices_};
    const double time=shownTime(st,s.showNeutrinos);
    const auto& reco=st.reco;
    if (!revision_ || time!=time_ || s.seed!=last_.seed || s.process!=last_.process || s.sqrtS!=last_.sqrtS || s.B!=last_.B ||
        s.realistic!=last_.realistic || s.tracker!=last_.tracker || s.ecal!=last_.ecal || s.hcal!=last_.hcal || s.muon!=last_.muon ||
        s.showNeutrinos!=last_.showNeutrinos || s.showMet!=last_.showMet || track_!=st.selTrack || deposit_!=st.selDeposit || theme_!=c.id) {
        last_=s; time_=time; track_=st.selTrack; deposit_=st.selDeposit; theme_=c.id;
        static std::uint64_t serial=0;
        revision_=(1ull<<63)|++serial;
        vertices_.clear(); indices_.clear(); stats_={};
        const Color ec=hex(c.light?0x218457:0x5FD39A),hc=hex(c.light?0xA55D18:0xE7A35E),mu=hex(c.light?0x405CB7:0x8EA6F0);
        const Color accent=hex(c.light?0x985100:0xFFDE66);
        mesh.line({0,0,-kMuonOut.h},{0,0,kMuonOut.h},1,rgb(c.muted,.55f),rz|space);
        mesh.layer({0,0},{kPipeR,kTracker.h},rgb(c.muted,.4f));
        if (s.tracker) {
            for (double radius:kSiliconR) mesh.layer({0,0},{radius,kTracker.h},rgb(c.muted,.32f));
            mesh.layer({0,0},kTracker,rgb(c.muted,.6f));
        }
        if (s.ecal) mesh.layer(kEcalIn,kEcalOut,ec.withAlpha(.52f));
        if (s.hcal) mesh.layer(kHcalIn,kHcalOut,hc.withAlpha(.52f));
        if (s.muon) {
            mesh.layer(kMuonIn,kMuonOut,mu.withAlpha(.46f));
            for (auto station:kMuonStation) mesh.layer({0,0},station,mu.withAlpha(.38f));
        }
        for (int i=0;i<int(reco.deposits.size());++i) {
            const auto& d=reco.deposits[std::size_t(i)];
            if (time<d.t || (d.layer==Layer::Ecal?!s.ecal:!s.hcal)) continue;
            const bool sel=i==deposit_;
            mesh.tower(depositTower(reco,i),sel?accent:(d.layer==Layer::Ecal?ec:hc).withAlpha(track_>=0?.4f:.85f),sel);
            ++stats_.deposits;
        }
        std::vector<V3> pts;
        V3 tip;
        for (int i=0;i<int(reco.tracks.size());++i) {
            const auto& t=reco.tracks[std::size_t(i)];
            const bool nu=kind(t.id)==Kind::Neutrino;
            if ((nu && !s.showNeutrinos) || !flightPath(t,reco.B,time,pts,tip)) continue;
            ++stats_.tracks;
            const bool sel=i==track_;
            const Color col=sel?accent:particleColor(t.id,c).withAlpha(track_>=0 || deposit_>=0 ? .50f : .98f);
            const double width=sel?4:1.35+.55*std::log10(1+t.p0.E/.1);
            trackPieces(t,pts,[&](V3 a,V3 b){ mesh.line(a,b,width,col); });
            if (sel || time<t.t1) mesh.dot(tip,sel?4.5:2.6,col);
            if (t.end_==End::Decay && time>=t.t1) { mesh.dot(t.end,4,rgb(c.fg)); mesh.dot(t.end,2,col); }
        }
        for (const auto& hit:reco.hits) if (time>=hit.t && (hit.muon?s.muon:s.tracker)) {
            mesh.dot(hit.pos,hit.muon?3:1.85,hit.track==track_?accent:rgb(c.fg,.85f)); ++stats_.hits;
        }
        if (time<0) {
            double z=std::min(kMuonOut.h,-time*kC);
            for (double end:{-z,z}) mesh.dot({0,0,end},3,particleColor(kElectron,c));
        }
        if (st.event.ok && s.showMet && reco.met>1e-9 && time>=reco.tEnd) {
            const V3 end=V3{reco.metX,reco.metY,0}*(std::clamp(2*reco.met/st.event.sqrtS,.25,1.)*kMuonOut.r/reco.met);
            const Color met=hex(c.light?0xC2185B:0xFF6FB0);
            for (int j=0;j<10;++j) mesh.line(end*(j*.1),end*(j*.1+.065),2,met,xy|space);
            V3 side{-end.y*.04,end.x*.04,0};
            mesh.put(end,end*.9+side,end*.9-side,0,met,xy|space);
        }
        mesh.dot({},2.6,rgb(c.fg));
        stats_.segments=int(indices_.size()/3);
    }
    render::SurfaceDraw draw;
    draw.mesh.rev=revision_; draw.mesh.p=draw.mesh.packed=vertices_.data();
    draw.mesh.tri=indices_.data(); draw.mesh.nv=int(indices_.size()); draw.mesh.nt=draw.mesh.nv/3;
    draw.paneCount=l.count;
    auto& v=draw.view;
    v.aFront=float(kCamDist); v.aBack=float(kCamDist*kNearFrac);
    for (int i=0;i<l.count;++i) {
        const Pane& pane=l.p[i];
        auto p=pane.camera(s);
        draw.panes[i]={{float(p.cx),float(p.cy),float(p.scale),float(mask(pane.view))},
                       {float(pane.x),float(pane.y),float(pane.x+pane.w),float(pane.y+pane.h)}};
        if (pane.view==View::Space) {
            v.R[6]=float(-p.cp*p.sa); v.R[7]=float(p.sp); v.R[8]=float(p.cp*p.ca);
            v.plain[0]=float(p.ca); v.plain[1]=float(p.sa); v.plain[2]=float(p.cp); v.plain[3]=float(p.sp);
        }
    }
    onCard=gpu && r.surface(draw);
    if (!onCard) for (int i=0;i<l.count;++i) reference(r,mesh,l.p[i],s);
}
} // namespace collider
