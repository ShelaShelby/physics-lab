// Analytical XY and ROOT TEveRhoZProjection coordinates, before distortion.
static void testDisplay0132() {
    Settings s;
    auto panes = layout(s, 0, 0, 1200, 800);
    check(panes.count == 3 && panes.at(50,100)==0 && panes.at(950,100)==1 && panes.at(950,650)==2 && panes.at(-1,5)<0, "Split routing");
    check(layout(s,0,0,410,330).count==1 && s.view==View::Split, "small view retains preference");
    double x,y,d;
    for (int i=0;i<2;++i) {
        auto p=panes.p[i].camera(s);
        p.toScreen({3,-4,2},x,y,d);
        check(rel(x-p.cx,(i ? 2 : 3)*p.scale,1e-12) && rel(y-p.cy,(i ? 5 : 4)*p.scale,1e-12), "equal physical scales");
        panes.p[i].zoomAt(s,x,y,2);
        double xx,yy;
        panes.p[i].camera(s).toScreen({3,-4,2},xx,yy,d);
        check(std::hypot(xx-x,yy-y)<1e-8,"cursor anchor");
        resetView(s,panes.p[i].view);
        check(panes.p[i].camera(s).scale==p.scale,"reset scale");
    }
    V3 a,b;
    check(splitSeam({3,-1,0},{3,1,2},a,b) && a.z==1 && b.z==1 && signedRadius(a)==-3 && signedRadius(b)==3,"RZ two one-sided limits");
    check(kMuonOut.h==7 && kMuonOut.r==5.5 && kEcalOut.h==3.3 && kHcalOut.r==2.9,"model barrel and endcap dimensions");
    auto old=loadSettings({{"view","endon"},{"zoom","4"}});
    check(old.view==View::XY && old.xy.zoom==4 && loadSettings({{"view","3d"},{"zoom","2"}}).zoom==2,"legacy cameras");
    s.process=Process::MuMu;
    State st;
    refresh(s,st);
    replay(st);
    const double T=shownTime(st);
    st.selTrack=0;
    for (const Pane& pane: panes.p) {
        s.view=pane.view;
        check(!refresh(s,st) && st.selTrack==0 && st.madeSeed==1 && shownTime(st)==T,"layout preserves event, clock and selection");
        auto p=pane.camera(s);
        p.toScreen(st.reco.tracks[0].pts.back(),x,y,d);
        check(pickVisible(st,s,p,x,y,1).track<0,"future track hidden");
        endFlight(st);
        s.ecal=s.hcal=false;
        check(pickVisible(st,s,p,x,y,1).track==0,"same particle across cameras");
        const auto tower=depositTower(st.reco,0);
        p.toScreen((tower.base+tower.tip)*0.5,x,y,d);
        check(pickVisible(st,s,p,x,y,1).deposit<0,"hidden layer");
        replay(st);
    }
    ++s.seed;
    check(refresh(s,st) && st.selTrack<0,"selection cleared on event change");
    ScanInput in;
    in.window=ScanWindow::WW;
    in.process=Process::WW;
    auto scan=runScanCpu(in);
    check(scan.pdgMass==2*mass(kW) && scan.pdgWidth==find(kW)->width && std::string(countLabel(in.window))=="Maximum count","threshold and W width");
    check(std::string(countLabel(ScanWindow::Z))=="Peak energy","resonance label");
    check(theoryState(false,false)==Theory::Born && theoryState(true,false)==Theory::Pending && theoryState(true,true)==Theory::ISR,"ISR states");
    State jets;
    s.process=Process::Hadrons; s.seed=7; s.B=4; s.ecal=s.hcal=true;
    refresh(s,jets);
    const auto xy=panes.p[0].camera(s);
    for (const auto& dep:jets.reco.deposits) {
        xy.toScreen(dep.pos,x,y,d);
        jets.scrubT=0;
        check(pickVisible(jets,s,xy,x,y,1).deposit<0,"no future shower slices at time zero");
        break;
    }
    s.process=Process::TauTau; s.sqrtS=10; s.seed=3;
    refresh(s,jets);
    int invisible=0;
    for (const auto& t:jets.reco.tracks) if (kind(t.id)==Kind::Neutrino) {
        ++invisible;
        xy.toScreen(t.pts.back(),x,y,d);
        const auto h=pickVisible(jets,s,xy,x,y,1);
        check(h.track<0 || kind(jets.reco.tracks[std::size_t(h.track)].id)!=Kind::Neutrino,"hidden neutrinos never win");
    }
    check(invisible>0,"tau event exercises hidden neutrinos");
    Settings restored;
    restored.view=View::RZ;
    panes.p[1].pan(restored,20,-7);
    panes.p[1].zoomAt(restored,910,115,3);
    std::map<std::string,std::string> saved;
    saveSettings(restored,saved);
    auto again=loadSettings(saved);
    check(again.view==View::RZ && rel(again.rz.x,restored.rz.x,1e-8) && again.rz.zoom==3 && again.xy.zoom==1,"independent persisted camera");
}
