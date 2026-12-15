namespace sb=orbit::sandbox;
static std::string quantity(double value,const char* unit) {
    char buf[64];
    std::snprintf(buf,sizeof buf,"%.5g %s",value,unit);
    return buf;
}
static void sandboxInspector(AppState& app,Panel& p) {
    auto& box=app.view.box;
    auto& w=box.world;
    auto& b=w.bodies[w.selected];
    const char* kinds[]={"","Asteroid","Planet","Planet","Star","Black Hole","Planet"};
    pStat(p,b.name,kinds[b.kind]);
    pStat(p,"Speed",quantity(orbit::length(b.v)/units::kKm,"km/s"));
    const sb::Object* heavy=nullptr;
    for (auto& a:w.bodies) if (&a!=&b && (!heavy || a.gm>heavy->gm)) heavy=&a;
    if (heavy) {
        const double r=orbit::length(b.x-heavy->x);
        const auto v=b.v-heavy->v;
        pStat(p,"To "+heavy->name,quantity(r/units::kAU,"AU"));
        pStat(p,"Relative orbit",orbit::dot(v,v)*r<2*(heavy->gm+b.gm)?"Bound":"Escaping");
    } else pCaption(p,"Alone in space");
    auto choices=[&](const char* id,const std::vector<std::string>& labels) {
        int i=-1;
        pSegmented(p,id,labels,&i);
        return i;
    };
    double earth=orbit::kRealGMEarthAlone;
    pStat(p,"Mass",quantity(b.gm/earth,"Earths"));
    float mass=float(std::log10(b.gm/earth));
    if (pSlider(p,"box.mass",&mass,-6,9)) b.gm=earth*std::pow(10.,mass);
    switch (choices("box.scale",{"÷2","×2","×10"})) {
    case 0: b.gm/=2; break;
    case 1: b.gm*=2; break;
    case 2: b.gm*=10; break;
    }
    switch (choices("box.units",{"1 Earth","1 Jupiter","1 Sun"})) {
    case 0: b.gm=earth; break;
    case 1: b.gm=orbit::kRealGM[5]; break;
    case 2: b.gm=units::kGMSun; break;
    }
    pStat(p,b.kind==sb::Hole?"Schwarzschild radius":"Radius",quantity(b.radius()/units::kKm,"km"));
    if (b.kind!=sb::Hole) {
        float size=float(std::log10(b.size/units::kKm));
        if (pSlider(p,"box.radius",&size,0,7)) b.size=units::kKm*std::pow(10.,size);
    }
    pHeading(p,"Speed");
    switch (choices("box.speed",{"÷2","×1.2","×2","Reverse","Stop"})) {
    case 0: b.v=b.v*.5; break;
    case 1: b.v=b.v*1.2; break;
    case 2: b.v=b.v*2; break;
    case 3: b.v=b.v*(-1); break;
    case 4: b.v={}; break;
    }
    if (pCheck(p,"box.follow","Follow",&box.tracking)) app.view.ox=app.view.oy=0;
    if (pButton(p,"box.delete","Delete "+b.name)) {
        w.note("Deleted "+b.name);
        w.erase(w.selected);
    }
}
static void sandboxControls(AppState& app,Panel& p,const SectionFn& section) {
    auto& w=app.view.box.world;
    if (w.selected<0) app.view.box.tracking=false;
    if (w.selected>=0 && section("inspect","Inspector",true)) sandboxInspector(app,p);
    if (section("starters","Starting scene",true)) {
        const char* names[]={"Solar System","Empty space","Binary stars + planet","Three-body dance","Rogue black hole"};
        for (int i=0;i<5;i++) {
            std::string id="box.preset."+std::to_string(i);
            if (pRow(p,id.c_str(),names[i],w.preset==i)) openSandbox(app,sb::Preset(i));
        }
        if (pButton(p,"box.reset","Reset")) openSandbox(app,w.preset);
        pCaption(p,"Space pauses or plays. Select a body to edit it. Right-drag to move the view.");
    }
    if (section("chaos","Try a change",true)) {
        for (int i=0;i<int(w.bodies.size());i++) {
            if (w.bodies[i].name=="Sun" && pButton(p,"box.noSun","Delete the Sun")) {
                w.erase(i);
                w.note("Deleted the Sun");
                break;
            }
        }
        for (auto& b:w.bodies) if (b.kind==sb::Jupiter) {
            if (pButton(p,"box.big","10× Jupiter")) { b.gm*=10; w.note("Jupiter mass ×10"); }
            break;
        }
        if (pButton(p,"box.drop","Drop rogue star")) w.incoming(sb::Star);
    }
    if (section("speed","Time speed",true)) {
        pBody(p,tspeedText(app.set.tspeed));
        float ts=float(app.set.tspeed);
        if (pSlider(p,"speed.slider",&ts,float(units::kTspeedMin),float(units::kTspeedMax))) app.set.tspeed=ts;
        pCaption(p,"Time can slow during close passes. Up to 64 bodies.");
    }
    if (section("limits","What is modelled",true)) {
        pCaption(p,"Newtonian point masses. No relativistic precession or loss of mass or energy to gravitational waves. Ripples mark mergers only.");
        pCaption(p,"Inelastic mergers keep mass and momentum. No cratering or lost ejecta. Debris is visual. Black holes leave the sky unchanged. Try Black Hole Lab for lensing.");
        pCaption(p,"The dotted path estimates a light body's flight with the other bodies held still. Auto-orbit uses the strongest pull. Bound or escaping compares just the selected pair.");
        pCaption(p,"Solar System starts at the JPL reference epoch. Earth includes the Moon. Asteroids use Ceres. Small bodies have enlarged markers.");
        pCaption(p,"Planned for Parts 2 and 3 — live temperatures, freezing and burning surfaces, star ignition and Roche-limit tidal shredding.");
    }
}
