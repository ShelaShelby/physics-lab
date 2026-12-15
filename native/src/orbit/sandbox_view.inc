// Orthographic camera. The two screen axes also define the placement plane.
void OrbitView::drawSandbox(render::Renderer2D& R,ImDrawList* dl,double x0,double y0,double scale,
                            const ViewSettings& set,double W,double H) {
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
    if (w.selected<0) box.tracking=false;
    box.centre=box.tracking?w.bodies[w.selected].x:Vec3{};
    box.originX=W/2+fx+ox;
    box.originY=H/2+oy;
    box.px=std::min(W,H)/34*std::pow(10.,set.zoom)/kSimLength;
    double a=set.view3D?yaw:0, b=set.view3D?pitch:0;
    if (set.sky!=SkyMode::Off)
        drawSky(R,text,W,H,std::cos(a),-std::sin(a),std::cos(b),-std::sin(b),ConsMode::Off,.23,skyData(),SkyLens{});
    box.right={std::cos(a),std::sin(a),0};
    box.up={-std::sin(a)*std::cos(b),std::cos(a)*std::cos(b),std::sin(b)};
    Vec3 normal=cross(box.right,box.up);
    auto screen=[&](Vec3 x) {
        Vec3 d=x-box.centre;
        return Vec3{box.originX+dot(d,box.right)*box.px,box.originY-dot(d,box.up)*box.px,dot(d,normal)};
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
    box.marks.clear();
    for (int i=0;i<int(w.bodies.size());i++) {
        const auto& body=w.bodies[i];
        Vec3 p=screen(body.x);
        double r=box.px*body.radius();
        box.marks.push_back({i,p.x,p.y,r,p.z});
        Vec3 prev{};
        int j=0;
        for (auto x:body.trail) {
            Vec3 q=screen(x);
            if (j) R.line(prev.x,prev.y,q.x,q.y,1.5,(body.kind==sb::Star?gold:cyan).withAlpha(.68f*float(j)/float(body.trail.size())));
            prev=q;
            ++j;
        }
    }
    std::stable_sort(box.marks.begin(),box.marks.end(),[](auto& l,auto& r){return l.depth<r.depth;});
    for (auto& m:box.marks) {
        const auto& body=w.bodies[m.index];
        bool hole=body.kind==sb::Hole, star=body.kind==sb::Star;
        double r=hole?m.r:std::max(m.r,star?8.:body.kind==sb::Asteroid?3.:5.);
        if (m.x<-r-50 || m.y<-r-50 || m.x>W+r+50 || m.y>H+r+50) continue;
        Color col=star?sunColour():hole?rgba(194,155,255):body.kind==sb::Jupiter?gold:body.kind==sb::Earth?cyan:rgba(195,202,225);
        if (hole) {
            R.disc(m.x,m.y,r,rgba(0,0,0));
            R.ring(m.x,m.y,std::max(8.,r+1),1.6,col);
        } else if (star) {
            glow({m.x,m.y,0},r*4,gold.withAlpha(.65f));
            R.disc(m.x,m.y,r,col);
        } else R.sphere(m.x,m.y,r,col,-.48,-.64,.6);
        if (m.index==w.selected) R.ring(m.x,m.y,std::max(13.,r+5),1.6,kHL);
        if ((star || hole || m.index==w.selected || w.bodies.size()<=5) && r<H*.4)
            text.text(body.name,m.x,m.y-std::max(17.,r+9),12,col);
    }
    for (auto& e:w.effects) {
        Vec3 p=screen(e.x);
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
            if (std::hypot(point.x-prev.x,point.y-prev.y)<5) continue;
            R.disc(point.x,point.y,1.6,gold);
            prev=point;
        }
    }
    if (w.bodies.empty() && !box.aiming)
        text.text("Choose a body below, then drag to launch it",W/2+fx,H/2,15,kFg);
    double y=H-set.reserveBottom-75;
    for (auto& line:w.log) { text.text(line,18,y,12,kFg,0); y-=21*set.textScale; }
    scaleLen=90;
    char label[64];
    std::snprintf(label,sizeof label,"%.3g AU",scaleLen/box.px/kAU);
    scaleText=label;
}
