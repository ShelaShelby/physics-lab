void OrbitView::drawSandbox(render::Renderer2D& R,ImDrawList* dl,double x0,double y0,double scale,
                            const SolarSystem& sys,const ViewSettings& set,double W,double H) {
    namespace sb=sandbox;
    TextPainter text{dl,ImGui::GetFont(),x0,y0,scale};
    setPictureColours(true,set.theme);
    g_textScale=set.textScale;
    g_minTextPx=set.minTextPx;
    g_minTextU=set.minTextU;
    g_skyHalo=true;
    R.rect(0,0,W,H,kBg);
    R.setSpace(kBg);
    hits_.clear();
    held_=false;
    cardOk=false;
    auto& w=box.world;
    if (!box.followed() && (follow || box.tracking)) followSandbox(false);
    zoomCap_=zoomCapFor(sys,set,W,H);
    const double px=std::min(W,H)/34*std::pow(10.,std::min(zoomCap_,set.zoom))/kSimLength;
    ViewCam& cam=box.cam;
    cam=makeCamera(*this,{},px,W,H,set.view3D);
    if (box.tracking) {
        const Vec3 target=w.bodies[w.selected].x;
        cdep=holdDepth(cam.depth(target.x,target.y,target.z));
        double x=0,y=0;
        cam.plane(target.x,target.y,target.z,x,y);
        holdAt(x,y,W,H,set);
    }
    finishCamera(cam,*this,cdep);
    if (set.sky!=SkyMode::Off) {
        SkyLens lens;
        if (cam.d3) { lens.pinhole=true; lens.ppx=cam.ppx; lens.ppy=cam.ppy; lens.F=cam.F; }
        drawSky(R,text,W,H,cam.ca,cam.sa,cam.cb,cam.sb,ConsMode::Off,set.sky==SkyMode::Full?.45:.1,skyData(),lens);
    }
    PlanetPainter painter{R,cam,set,kNBodyRefJD+w.elapsed/kDay,kNBodyRefJD,nullptr};
    auto project=[&](Vec3 x) { return cam.proj(x.x,x.y,x.z); };
    auto screen=[&](Vec3 x) {
        const Q q=project(x);
        return Vec3{q.first,q.second,q.f};
    };
    auto glow=[&](Vec3 p,double r,Color color) {
        render::Renderer2D::Blob dot{};
        dot.x=float(p.x);
        dot.y=float(p.y);
        dot.r=float(r);
        dot.kind=4;
        dot.c0=color;
        R.blobs(&dot,1,true);
    };
    const Color cyan=rgba(90,224,255), gold=rgba(255,188,86);
    auto colour=[](const sb::Object& body) {
        if (body.kind==sb::Star) return sunColour();
        if (body.kind==sb::Hole) return rgba(194,155,255);
        for (std::size_t i=0;i<kPlanetCount;i++) if (body.visual==kPlanets[i].name) {
            int rgb[3]{};
            render::pointColour(body.visual,kPlanets[i].color,rgb);
            return rgba(rgb[0],rgb[1],rgb[2]);
        }
        return rgba(195,202,225);
    };
    box.marks.clear();
    const double maxRadius=8*std::hypot(W,H);
    const double grow=std::clamp(std::pow(10.,.5*set.zoom),1.,3.2);
    for (int i=0;i<int(w.bodies.size());i++) {
        const auto& body=w.bodies[i];
        const Color col=colour(body);
        LinePen pen{R,W,H,1.5,col};
        pen.cam=&cam;
        int j=0;
        for (auto x:body.trail) {
            pen.c=col.withAlpha(.68f*float(j++)/float(body.trail.size()));
            pen.to(project(x));
        }
        const Q q=project(body.x);
        if (q.f<=0) continue;
        const double real=cam.d3?sphereScreenRadius(cam,q,body.radius()):px*body.radius();
        const double marker=set.trueScale || body.kind==sb::Hole ? 0 :
            (3+1.6*std::sqrt(body.radius()/kEarthRadius))*grow*q.f;
        box.marks.push_back({i,q,std::min(std::max(real,marker),maxRadius),real>=marker});
    }
    std::stable_sort(box.marks.begin(),box.marks.end(),[](auto& l,auto& r){return l.q.dep<r.q.dep;});
    for (const auto& m:box.marks) {
        const auto& body=w.bodies[m.index];
        const Q& q=m.q;
        const double x=q.first, y=q.second;
        const bool hole=body.kind==sb::Hole, star=body.kind==sb::Star;
        const double r=m.r, reach=4*r+50;
        if (x<-reach || y<-reach || x>W+reach || y>H+reach) continue;
        const Color col=colour(body);
        SpinCtx sc{};
        if (hole) {
            R.disc(x,y,r,rgba(0,0,0));
            if (r<12) R.ring(x,y,std::max(8.,r+1),1.6,col.withAlpha(float(std::min(1.,(12-r)/5))));
        } else if (star) {
            const double sr=std::max(r,4.);
            glow({x,y,0},sr*4,gold.withAlpha(.45f));
            const bool spins=painter.spinCtx("Sun",sc);
            R.sunBall(x,y,sr,spins?sc.K:nullptr,nullptr,0);
        } else if (r<2.5) {
            R.fadeDisc(x,y,7,col.withAlpha(.35f));
            R.disc(x,y,4,kBg);
            R.disc(x,y,2.8,col);
        } else {
            const Vec3 u=w.lightDirection(body.x);
            const bool lit=dot(u,u)>0;
            const Light3 sun=lit?Light3{dot(u,cam.right()),-dot(u,cam.up()),dot(u,cam.normal())}:Light3{0,0,1};
            if (!painter.spinCtx(body.visual,sc)) sc.K[0]=sc.K[4]=sc.K[8]=1;
            const RingSet ringsHere=painter.ringSet(body.visual);
            const double elevation=dot(sc.pole,u);
            const double radius=m.physical?body.radius():r*q.Z/cam.F;
            const double ringR=cam.d3?cam.F*radius/q.Z:r;
            render::Renderer2D::PlanetLight pl{};
            pl.air=body.visual=="Earth";
            painter.drawRings(ringsHere,&sc,q,ringR,sun,elevation,true,lit?1.:0.);
            painter.planet(body.visual,q,r,radius,col,sun,sc,ringsHere,elevation,lit?1.:-.004,pl);
            painter.drawRings(ringsHere,&sc,q,ringR,sun,elevation,false,lit?1.:0.);
        }
        if (m.index==w.selected) R.ring(x,y,std::max(13.,r+5),1.6,kHL.withAlpha(float(closeUpFade(r,W,H))));
    }

    // At overview the inner planets can be only a few points apart. Give each a
    // separate clickable name with a leader when the name has to move aside.
    const double size=TextPainter::pixels(13,scale)/scale;
    for (auto& m:box.marks) {
        const auto& body=w.bodies[m.index];
        const double x=m.q.first, y=m.q.second;
        if (m.r>H*.4 || x<0 || x>W-set.insetRight || y<set.insetTop || y>H-set.reserveBottom) continue;
        if (w.bodies.size()>10 && m.index!=w.selected && body.kind!=sb::Star && body.kind!=sb::Hole) continue;
        const double width=text.width(body.name,13)+8;
        const double gap=std::max(m.r+9,16.);
        for (int i=0;i<22;i++) {
            const double side=i<2?0.:i%2?1.:-1.;
            const double tx=x+side*(gap+width/2);
            // Try alternating rows above and below the body, nearest first.
            const int row=(i-2)/2;
            const double offset=(row%2?1.:-1.)*(row/2+.5)*(size+7);
            const double ty=i==0?y-gap:i==1?y+gap+size:y+size*.35+offset;
            const LabelBox b=labelBox(tx,ty,width,size,.5);
            if (b.x0<0 || !labelClear(b,W,H,{set.insetTop,set.reserveBottom,set.insetRight})) continue;
            bool clear=true;
            for (const auto& other:box.marks) {
                const auto& a=other.label;
                if (a.x1>a.x0 && a.x0<b.x1 && a.x1>b.x0 && a.y0<b.y1+2 && a.y1>b.y0-2) clear=false;
                const double pad=std::max(7.,other.r);
                if (other.q.first>b.x0-pad && other.q.first<b.x1+pad &&
                    other.q.second>b.y0-pad && other.q.second<b.y1+pad) clear=false;
            }
            if (!clear) continue;
            m.label=b;
            if (side!=0) R.line(x+side*4,y,tx-side*width/2,ty-size*.35,1,colour(body).withAlpha(.8f));
            text.text(body.name,tx,ty,13,m.index==w.selected?kHL:kFg);
            break;
        }
    }
    for (auto& e:w.effects) {
        Vec3 p=screen(e.x);
        if (p.z<=0) continue;
        float fade=float(1-e.age/1.5);
        Color c=(e.wave?cyan:gold).withAlpha(fade);
        if (reduceMotion) { R.ring(p.x,p.y,18,2,c); continue; }
        glow(p,(e.wave?35:65)*fade,c);
        for (int i=0;i<(e.wave?3:1);i++) {
            double r=12+e.age*105-i*18;
            if (r>10) R.ring(p.x,p.y,r,2*fade,c);
        }
        for (auto& particle:e.debris) {
            Vec3 q=screen(particle.x);
            if (q.z<=0) continue;
            glow(q,6,c);
            R.disc(q.x,q.y,1.5,c);
        }
    }
    if (box.aiming) {
        Vec3 p=screen(box.start), q=screen(box.start+box.velocity*kSimTime);
        R.ring(p.x,p.y,7,2,cyan);
        R.line(p.x,p.y,q.x,q.y,1.6,cyan);
        R.disc(q.x,q.y,3,cyan);
        Vec3 prev=p;
        for (auto x:w.predict(box.start,box.velocity)) {
            Vec3 point=screen(x);
            if (point.z<=0 || std::hypot(point.x-prev.x,point.y-prev.y)<5) continue;
            R.disc(point.x,point.y,1.6,gold);
            prev=point;
        }
    }
    if (w.bodies.empty() && !box.aiming)
        text.text("Choose a body in Controls, then drag to launch it",W/2+fx,H/2,15,kFg);
    double y=H-set.reserveBottom-75;
    for (auto& line:w.log) { text.text(line,18,y,12,kFg,0); y-=21*set.textScale; }
    scaleLen=90;
    char label[64];
    std::snprintf(label,sizeof label,"%.3g AU",scaleLen/px/kAU);
    scaleText=label;
}
