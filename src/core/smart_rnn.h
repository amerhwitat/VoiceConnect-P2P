// Small, trainable recurrent next-action model for local usage sequences.
// This is an RNN predictor, not a language model or conversational AI.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>

namespace vc {
class SmartRnn {
public:
    static constexpr int kInputs=3, kHidden=8, kOutputs=3;
    SmartRnn() { initialize(); }
    void observe(int event) {
        if(event<0||event>=kInputs)return;
        const auto stateBefore=hidden_;
        if(last_>=0) {
            const auto h=forward(last_, hidden_before_last_);
            train(h, hidden_before_last_, last_, event);
            hidden_=forward(last_, hidden_before_last_);
            hidden_before_last_=stateBefore;
        }
        hidden_=forward(event, hidden_);
        last_=event;
        ++observations_;
    }
    int predictNext() const {
        auto y=output(hidden_); return static_cast<int>(std::distance(y.begin(),std::max_element(y.begin(),y.end())));
    }
    uint64_t observations() const { return observations_; }
    std::string serialize() const {
        std::ostringstream o; o.precision(9);
        o<<observations_<<' '<<last_<<' ';
        write(o,wxh_);write(o,whh_);write(o,why_);write(o,bh_);write(o,by_);write(o,hidden_);write(o,hidden_before_last_);
        return o.str();
    }
    bool deserialize(const std::string& raw) {
        std::istringstream in(raw); uint64_t obs=0; int last=-1;
        if(!(in>>obs>>last)||last < -1||last>=kInputs)return false;
        if(!read(in,wxh_)||!read(in,whh_)||!read(in,why_)||!read(in,bh_)||!read(in,by_)||!read(in,hidden_)||!read(in,hidden_before_last_))return false;
        observations_=obs;last_=last;return true;
    }
private:
    template<size_t N> static void write(std::ostringstream& o,const std::array<float,N>& a){for(float v:a)o<<v<<' ';}
    template<size_t N> static bool read(std::istringstream& in,std::array<float,N>& a){for(float& v:a)if(!(in>>v)||!std::isfinite(v))return false;return true;}
    void initialize(){
        for(size_t i=0;i<wxh_.size();++i)wxh_[i]=0.035f*std::sin(static_cast<float>(i+1)*1.7f);
        for(size_t i=0;i<whh_.size();++i)whh_[i]=0.025f*std::cos(static_cast<float>(i+3)*0.7f);
        for(size_t i=0;i<why_.size();++i)why_[i]=0.03f*std::sin(static_cast<float>(i+5)*0.9f);
    }
    std::array<float,kHidden> forward(int input,const std::array<float,kHidden>& prev) const {
        std::array<float,kHidden> h{};
        for(int j=0;j<kHidden;++j){float z=bh_[j]+wxh_[j*kInputs+input];for(int k=0;k<kHidden;++k)z+=whh_[j*kHidden+k]*prev[k];h[j]=std::tanh(z);}
        return h;
    }
    std::array<float,kOutputs> output(const std::array<float,kHidden>& h) const {
        std::array<float,kOutputs> y{};float sum=0;
        for(int i=0;i<kOutputs;++i){float z=by_[i];for(int j=0;j<kHidden;++j)z+=why_[i*kHidden+j]*h[j];y[i]=std::exp((std::max)(-20.0f,(std::min)(20.0f,z)));sum+=y[i];}
        if (sum > 0) { for (float& v : y) v /= sum; }
        return y;
    }
    void train(const std::array<float,kHidden>& h,const std::array<float,kHidden>& prev,int input,int target){
        const auto y=output(h);std::array<float,kOutputs> dy{};std::array<float,kHidden> dh{};
        for(int i=0;i<kOutputs;++i)dy[i]=y[i]-(i==target?1.0f:0.0f);
        for(int j=0;j<kHidden;++j)for(int i=0;i<kOutputs;++i)dh[j]+=why_[i*kHidden+j]*dy[i];
        constexpr float lr=0.025f;
        for(int i=0;i<kOutputs;++i){by_[i]-=lr*dy[i];for(int j=0;j<kHidden;++j)why_[i*kHidden+j]-=lr*dy[i]*h[j];}
        for(int j=0;j<kHidden;++j){const float dz=dh[j]*(1.0f-h[j]*h[j]);bh_[j]-=lr*dz;wxh_[j*kInputs+input]-=lr*dz;for(int k=0;k<kHidden;++k)whh_[j*kHidden+k]-=lr*dz*prev[k];}
    }
    std::array<float,kHidden*kInputs> wxh_{};
    std::array<float,kHidden*kHidden> whh_{};
    std::array<float,kOutputs*kHidden> why_{};
    std::array<float,kHidden> bh_{};
    std::array<float,kOutputs> by_{};
    std::array<float,kHidden> hidden_{},hidden_before_last_{};
    int last_=-1;uint64_t observations_=0;
};
} // namespace vc
