#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace OpenWater
{
// Dissolved and suspended matter. Napierian coefficients per metre.
struct Constituents
{
    double cdom440=.3;           // dissolved organic absorption at 440 nm
    double cdomSlope=.017;       // per nm
    double particle550=.3;       // total particle scattering at 550 nm
    double particleExponent=.7;  // (550/lambda)^n
    double backscatterRatio=.0183; // Petzold average particle
    double sediment440=0;        // mineral absorption at 440 nm
};
// Starting points, not surveys of real rivers.
// The water shader scatters once, so the last two are only qualitative.
inline constexpr Constituents ClearStream{};
inline constexpr Constituents ForestStream{1.5,.017,.5};
inline constexpr Constituents TanninRiver{10,.017,1};
inline constexpr Constituents GlacialMelt{.1,.017,20,.3,.0183,.2};
inline constexpr Constituents TurbidRiver{2,.017,20,.7,.0183,1.6};

// Linear sRGB, per metre. Divide by 100 for Unreal materials.
struct Optics { std::array<double,3> absorption{},scattering{}; };

namespace Spectrum
{
struct Band { double nm,water,rgb[3]; };
// Pure water: Pope and Fry 1997, https://omlc.org/spectra/water/data/pope97.txt
// RGB: CIE 1931 2 degree observer times D65, in linear sRGB. Each column sums
// to one, so clear water leaves D65 white. https://cie.co.at/data-tables
inline constexpr Band Bands[]={
    {400, 0.00663, {0.00127, -0.00109, 0.00770}},
    {410, 0.00473, {0.00341, -0.00299, 0.02121}},
    {420, 0.00454, {0.00971, -0.00871, 0.06311}},
    {430, 0.00495, {0.01747, -0.01628, 0.12423}},
    {440, 0.00635, {0.02108, -0.02123, 0.18042}},
    {450, 0.00922, {0.01554, -0.01935, 0.20455}},
    {460, 0.00979, {0.00171, -0.01064, 0.19359}},
    {470, 0.01060, {-0.01613, 0.00402, 0.14771}},
    {480, 0.01270, {-0.03324, 0.02182, 0.09212}},
    {490, 0.01500, {-0.04694, 0.03985, 0.04853}},
    {500, 0.02040, {-0.06414, 0.06416, 0.02356}},
    {510, 0.03250, {-0.08286, 0.09583, 0.00692}},
    {520, 0.04090, {-0.09067, 0.12601, -0.00530}},
    {530, 0.04340, {-0.08056, 0.14609, -0.01211}},
    {540, 0.04740, {-0.05219, 0.14884, -0.01540}},
    {550, 0.05650, {-0.01186, 0.14091, -0.01648}},
    {560, 0.06190, {0.03777, 0.12161, -0.01561}},
    {570, 0.06950, {0.09212, 0.09561, -0.01365}},
    {580, 0.08960, {0.14522, 0.06674, -0.01117}},
    {590, 0.13510, {0.18268, 0.03673, -0.00822}},
    {600, 0.22240, {0.20799, 0.01367, -0.00587}},
    {610, 0.26440, {0.20748, -0.00168, -0.00397}},
    {620, 0.27550, {0.17900, -0.00884, -0.00252}},
    {630, 0.29160, {0.13383, -0.00980, -0.00149}},
    {640, 0.31080, {0.09346, -0.00824, -0.00086}},
    {650, 0.34000, {0.05850, -0.00569, -0.00048}},
    {660, 0.41000, {0.03422, -0.00350, -0.00026}},
    {670, 0.43900, {0.01870, -0.00196, -0.00013}},
    {680, 0.46500, {0.00949, -0.00101, -0.00007}},
    {690, 0.51600, {0.00435, -0.00047, -0.00003}},
    {700, 0.62400, {0.00358, -0.00039, -0.00002}},
};
inline double Absorption(const Constituents& w,const Band& b)
{
    return b.water+w.cdom440*std::exp(-w.cdomSlope*(b.nm-440))
        +w.sediment440*std::exp(-.0123*(b.nm-440));
}
// Forward scattering stays in the beam. An isotropic medium sends half its
// light back, so twice the backscatter gives the same upwelling light.
inline double IsotropicScattering(const Constituents& w,double nm)
{
    // Morel 1974 for fresh water.
    const double molecules=.00222*std::pow(500/nm,4.32);
    return 2*w.backscatterRatio*w.particle550*std::pow(550/nm,w.particleExponent)+molecules;
}
}

// Match each band's transmission and in-scatter over pathMetres, normally down
// and back. A mean of the spectrum would absorb too much in deep water.
inline bool ReduceOptics(const Constituents& w,Optics& out,double pathMetres=2)
{
    const auto in=[](double v,double low,double high) { return v>=low && v<=high; };
    if (!in(w.cdom440,0,50) || !in(w.cdomSlope,.0049,.0301) || !in(w.particle550,0,200) ||
        !in(w.particleExponent,-1,4) || !in(w.backscatterRatio,0,.5) ||
        !in(w.sediment440,0,50) || !in(pathMetres,.1,20)) return false;
    Optics result;
    for (int c=0;c<3;++c)
    {
        double z=pathMetres,through=0,back=0;
        const auto eval=[&]
        {
            through=back=0;
            for (const auto& b : Spectrum::Bands)
            {
                const double s=Spectrum::IsotropicScattering(w,b.nm);
                const double k=Spectrum::Absorption(w,b)+s,t=std::exp(-k*z);
                through+=b.rgb[c]*t;
                back+=b.rgb[c]*s*(1-t)/k;
            }
        };
        eval();
        if (through<.05)
        {
            // Saturated water can leave the sRGB gamut. Match the longest path
            // that stays inside, so the result varies smoothly with the inputs.
            double low=0,high=z;
            for (int i=0;i<40;++i)
            {
                z=.5*(low+high);
                eval();
                (through<.05 ? high : low)=z;
            }
            z=low;
            eval();
        }
        through=std::clamp(through,.05,1-1e-9);
        const double k=-std::log(through)/z;
        const double s=std::clamp(back*k/(1-through),0.,k);
        result.scattering[c]=s;
        result.absorption[c]=k-s;
    }
    out=result;
    return true;
}
}
