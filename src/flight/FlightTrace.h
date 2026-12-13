#pragma once
// DOGFIGHT gameplay-only flight trace: W/S/A/D/Q/E are sampled from the
// existing focused GameInput snapshot, never from global keyboard hooks.
#include "FlightDynamics.h"
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace dogflight {
struct TraceInput {
    bool focused=false;
    bool w=false,s=false,a=false,d=false,q=false,e=false;
    bool pitchForward=false,pitchAft=false;
    bool pitchAxisActive=false;
    double pitchAxisValue=0;
};
class FlightTrace {
public:
    void Begin(const std::filesystem::path& executableDirectory, int aircraft) {
        End();
        const auto directory=executableDirectory/"flight-telemetry";
        std::filesystem::create_directories(directory);
        const auto now=std::chrono::system_clock::now();
        const std::time_t t=std::chrono::system_clock::to_time_t(now);
        std::tm local{};
        localtime_s(&local,&t);
        char stamp[32]{};
        std::strftime(stamp,sizeof(stamp),"%Y%m%d-%H%M%S",&local);
        const auto millis=std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count()%1000;
        file_=directory/(std::string("dogfight-")+(aircraft==0?"blue-":"red-")
            +stamp+"-"+std::to_string(millis)+".csv");
        stream_.open(file_,std::ios::out|std::ios::trunc);
        if(!stream_) throw std::runtime_error("DOGFIGHT could not create flight telemetry CSV");
        stream_ << "elapsed_s,sim_s,frame_dt_s,focused,key_W,key_S,key_A,key_D,key_Q,key_E,"
                   "action_stick_forward,action_stick_aft,pitch_axis_active,pitch_axis_norm,"
                   "pitch_command_norm,roll_command_norm,yaw_command_norm,"
                   "jsbsim_elevator_cmd_norm,jsbsim_elevator_actual_rad,"
                   "pitch_deg,roll_deg,pitch_rate_rad_s,pitch_accel_rad_s2,aoa_deg,"
                   "aero_pitch_moment_lbft,vertical_speed_fps,tas_kts,"
                   "altitude_ft,load_factor_g\n";
        stream_ << std::fixed << std::setprecision(9);
        stream_.flush();
        start_=std::chrono::steady_clock::now();
        rows_=0;
        prevW_=prevS_=false;
        std::cout<<"[FlightTrace] Recording gameplay input + JSBSim: "<<file_.string()<<"\n";
    }
    void Frame(double dt, const TraceInput& k, const Controls& c, const State& s) {
        if(!stream_) return;
        const double t=std::chrono::duration<double>(std::chrono::steady_clock::now()-start_).count();
        stream_ << t << ',' << s.simTimeS << ',' << dt << ',' << int(k.focused) << ','
            << int(k.w) << ',' << int(k.s) << ',' << int(k.a) << ','
            << int(k.d) << ',' << int(k.q) << ',' << int(k.e) << ','
            << int(k.pitchForward) << ',' << int(k.pitchAft) << ','
            << int(k.pitchAxisActive) << ',' << k.pitchAxisValue << ','
            << c.pitch << ',' << c.roll << ',' << c.yaw << ','
            << s.elevatorCommandNorm << ',' << s.elevatorActualRad << ','
            << s.pitchRad*57.29577951308232 << ',' << s.rollRad*57.29577951308232 << ',' << s.pitchRateRadS << ','
            << s.pitchAccelRadS2 << ',' << s.angleOfAttackDeg << ','
            << s.aeroPitchMomentLbFt << ',' << s.verticalSpeedFps << ','
            << s.airspeedKts << ',' << s.altitudeM/0.3048 << ',' << s.loadFactorG << '\n';
        ++rows_;
        if(rows_%30==0 || k.w!=prevW_ || k.s!=prevS_) stream_.flush();
        prevW_=k.w;prevS_=k.s;
    }
    void End() {
        if(!stream_.is_open()) return;
        stream_.flush();
        stream_.close();
        std::cout<<"[FlightTrace] Saved "<<rows_<<" frames to "<<file_.string()<<"\n";
    }
    ~FlightTrace(){End();}
    bool Active() const noexcept{return stream_.is_open();}
    const std::filesystem::path& Path() const noexcept{return file_;}
private:
    std::ofstream stream_;
    std::filesystem::path file_;
    std::chrono::steady_clock::time_point start_{};
    std::uint64_t rows_=0;
    bool prevW_=false,prevS_=false;
};
} // namespace dogflight
