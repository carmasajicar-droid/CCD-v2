// Opt-in Release benchmark. Supply CCD_PERF=before once, then CCD_PERF=after.
TEST(EnginePerf, Stereo32) {
    auto pass=SystemStats::getEnvironmentVariable("CCD_PERF",{});
    if(pass.isEmpty()){
        // Default regression exercises the same-rate bypass and two loader rates.
        pass="test";
    }
    constexpr int block=128;
    using Clock=std::chrono::steady_clock;
    auto e=std::make_unique<Engine>();
    auto cfg=std::make_unique<Settings>();
    for(int frames:{35280,132300}){
        // The longer file must traverse the disk page pool even in a normal test run.
        TemporaryFile tmp(".wav");
        Sound snd;snd.file=tmp.getFile();
        MemoryOutputStream data;
        data.write("RIFF",4); data.writeInt(36+4*frames);
        data.write("WAVEfmt ",8); data.writeInt(16);
        data.writeShort(1); data.writeShort(2);
        data.writeInt(44100); data.writeInt(176400);
        data.writeShort(4); data.writeShort(16);
        data.write("data",4); data.writeInt(frames*4);
        for(int i=0;i<frames;++i){
            data.writeShort(short(13900*sin(.018*i+.000012*i*i)));
            data.writeShort(short(11300*cos(.317*i)+2000*sin(2.42*i)));
        }
        ASSERT_TRUE(snd.file.replaceWithData(data.getData(),data.getDataSize()));
        for(int rate:{44100,48000,96000})for(bool stream:{true,false}){
            if(pass=="test"&&rate!=48000)continue;
            e->prepare(rate,block); Kit kit;
            auto sample=e->load(snd,512,stream);
            ASSERT_TRUE(sample);
            ASSERT_EQ(Engine::isStream(sample),stream && frames>44100);
            for(int i=0;i<32;++i){kit.pads[i].push_back(sample); e->trigger(i,1,kit,*cfg);}
            AudioBuffer<float> audio(64,block);
            int blocks=int(.56*rate/block);
            std::vector<double> times;
            std::vector<float> signal;
            auto start=Clock::now();
            for(int i=0;i<blocks;++i){
                audio.clear();
                auto a=Clock::now();
                e->render(audio,0,block,*cfg);
                auto b=Clock::now();
                if(i>4)times.push_back(std::chrono::duration<double>(b-a).count()*rate/block*100);
                for(int c=0;c<2;++c) signal.insert(signal.end(),audio.getReadPointer(c),audio.getReadPointer(c)+block);
                ASSERT_GT(audio.getMagnitude(0,0,block),0.f);
                if(stream&&frames>44100)
                    std::this_thread::sleep_until(start+std::chrono::duration<double>((i+1.)*block/rate));
            }
            std::sort(times.begin(),times.end());
            auto id=String(frames)+"-"+String(rate)+(stream?"-stream":"-ram");
            auto ref=File::getCurrentWorkingDirectory().getChildFile("build-v2/perf-"+id+".raw");
            double err=0,maxErr=0; auto bytes=signal.size()*sizeof(float);
            if(pass=="before"){ASSERT_TRUE(ref.replaceWithData(signal.data(),bytes));}
            else if(pass=="after") {
                MemoryBlock in; ASSERT_TRUE(ref.loadFileAsData(in));ASSERT_EQ(in.getSize(),bytes);
                for(size_t j=0;j<signal.size();++j){
                    double d=signal[j]-static_cast<const float*>(in.getData())[j];
                    maxErr=std::max(maxErr,std::abs(d));err+=d*d;
                }
                EXPECT_LT(maxErr,.00001);
            }
            if(pass!="test") std::cout<<"PERF "<<id<<" mean/p95/max % "<<std::accumulate(times.begin(),times.end(),0.)/times.size()
                     <<" "<<times[times.size()*95/100]<<" "<<times.back()<<" rms/peak "<<sqrt(err/signal.size())<<" "<<maxErr<<std::endl;
        }
    }
}
TEST(EnginePerf, PitchCutoff) {
    constexpr int frames=132300,block=128;
    TemporaryFile tmp(".wav");
    Sound snd;snd.file=tmp.getFile();
    MemoryOutputStream data;
    data.write("RIFF",4); data.writeInt(36+4*frames);
    data.write("WAVEfmt ",8); data.writeInt(16);
    data.writeShort(1); data.writeShort(2);
    data.writeInt(44100); data.writeInt(176400);
    data.writeShort(4); data.writeShort(16);
    data.write("data",4); data.writeInt(frames*4);
    for(int i=0;i<frames;++i){
        data.writeShort(short(15500*sin(juce::MathConstants<double>::twoPi*1100*i/44100.)));
        data.writeShort(short(15500*sin(juce::MathConstants<double>::twoPi*18100*i/44100.)));
    }
    ASSERT_TRUE(snd.file.replaceWithData(data.getData(),data.getDataSize()));
    auto engine=std::make_unique<Engine>();
    auto cfg=std::make_unique<Settings>();
    engine->prepare(48000,block);engine->setOffline(true);
    auto sample=engine->load(snd,512,true);
    ASSERT_TRUE(Engine::isStream(sample));
    Kit kit;
    for(int i=0;i<32;++i)kit.pads[i].push_back(sample);
    const double edge=12*std::log2(2.*48000/44100);
    for(double pitch:{-12.,-3.,0.,3.,7.,12.,edge-.001,edge,edge+.001,19.,24.,36.}){
        double ratio=44100./48000*std::exp2(double(float(pitch))/12.);
        std::vector<float> signal[2][2];
        AudioBuffer<float> audio(64,block);
        std::vector<double> times[2];
        for(int run=0;run<2;run++){
            engine->prepare(48000,block);engine->referenceFilter=run==0;
            for(int i=0;i<32;++i)engine->trigger(i,1,kit,*cfg,i,float(pitch));
            for(int j=0;j<90;++j){
                audio.clear();
                auto a=std::chrono::steady_clock::now();
                engine->render(audio,0,block,*cfg);
                auto b=std::chrono::steady_clock::now();
                if(j<5)continue;
                times[run].push_back(std::chrono::duration<double>(b-a).count()*48000/block*100);
                for(int c=0;c<2;++c)signal[run][c].insert(signal[run][c].end(),audio.getReadPointer(c),audio.getReadPointer(c)+block);
            }
            std::sort(times[run].begin(),times[run].end());
        }
        double peak=0;
        auto magnitude=[&](int run,int c){
            const auto& v=signal[run][c];
            double x=0,y=0;
            for(int i=0;i<v.size();++i){
                auto phase=juce::MathConstants<double>::twoPi*(c?18100:1100)*ratio*i/44100;
                x+=v[i]*cos(phase);y+=v[i]*sin(phase);
                peak=std::max(peak,std::abs(double(v[i])-signal[0][c][i]));
            }
            return 2.*std::hypot(x,y)/v.size();
        };
        double old=magnitude(0,1),now=magnitude(1,1);
        EXPECT_NEAR(magnitude(1,0),magnitude(0,0),.0001);
        EXPECT_GT(magnitude(1,0),.44);
        EXPECT_NEAR(old,now,.00015);
        EXPECT_LT(peak,.00025);
        if(pitch>=12)EXPECT_LT(now,.00025);
        std::cout<<"PitchProbe "<<pitch<<" p95 "<<times[0][80]<<" "<<times[1][80]<<" 18k1 "<<old<<" "<<now<<" maxDiff "<<peak<<std::endl;
    }
}
