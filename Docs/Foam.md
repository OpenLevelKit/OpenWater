# Bubbles and foam

Look at the foot of Fern Falls. White froth sits on the surface, and a paler cloud hangs in the water below it. The froth is a raft of bubbles that have already come up. The cloud is made of bubbles that are still rising.

OpenWater follows both. Impacts and turbulence load the water with bubbles. They drift with the current, rise and pack into foam, and the foam bursts. This never changes depth, momentum, the volume ledger or a checkpoint.

## Where the method comes from

The model adapts Joel Wretborn, Sean Flynn and Alexey Stomakhin, [Guided Bubbles and Wet Foam for Realistic Whitewater Simulation](https://doi.org/10.1145/3528223.3530059), ACM Transactions on Graphics 41(4), article 117, 2022. We worked from the published equations.

Their system simulates particles offline. OpenWater has one depth and one current per cell, so we kept the parts that survive that change.

| Step | Paper | OpenWater |
| --- | --- | --- |
| Where air enters | Turbulent stress against surface tension, equation 27 | Same ratio, for an eddy of fixed size |
| How much | Fill to a target fraction, equation 33 | Same, filled over one eddy turnover |
| Bubble sizes | r⁻³ between two radii, equation 34 | Two classes that split the same distribution |
| Rising | Drag, equation 5, with two-way coupling | Terminal speed from the same drag, without coupling |
| Packing | Discard bubbles arriving under a full raft | Arrivals only cover what is still clear |
| Foam pulled under | Foam particles turn back into bubbles, algorithm 2 | Churning water returns part of the raft to the load |
| Bursting | Normal distribution, mean 1.5 to 2 s | Exponential, mean 1.75 s |
| Foam forces | Particle pressure, viscosity and cohesion | Not simulated |

## Entrainment

The paper takes the velocity change between two steps. That would make foam depend on the frame rate here. Instead we estimate the velocity left inside an eddy of L = 0.125 m from the local churn G, the rate of convergence plus 0.18 times the rotation.

- [u]² = L²G²/12, the variance of a linear flow across the eddy
- H = 1/L + |κ|, with κ the mean curvature the grid can see
- A = 2HL²ρ[u]² / (πγ), which is about 1.44 G²(1 + L|κ|)

The 1/L term is our assumption. An eddy strong enough to fold air under also crumples the surface at its own size, which the grid cannot resolve. With ρ = 1000 kg/m³ and γ = 0.072 N/m, air starts to enter at G ≈ 0.83 s⁻¹. Weaker eddies stay clear. A = 100 gives the largest air fraction, 0.3, through the top half eddy (6.25 cm). That depth is also our choice. Filling a whole eddy turned every breaking front into a flat white wall.

Slow water entrains less. The target fades in between 0.18 and 0.95 m/s on the GPU, 0.16 and 0.9 m/s on the CPU.

A coarse grid averages the eddies away and would entrain almost nothing. In turbulence, velocity differences grow as the cube root of distance (Kolmogorov 1941), so gradients fall as distance to the power −2/3. We raise G by (2Δx/L)^⅔ to recover the rate across one eddy. The gain is 1 on cells up to 6.25 cm, 1.59 at 12.5 cm and 2.52 at 25 cm. It stops growing at 4, because beyond 50 cm the gradient belongs to the mean flow. It fades out in water shallower than one eddy. A smooth current that turns or converges over several coarse cells gets the same gain, so it can foam more than it should.

Water running up a beach, a hull and falling water need detail the grid does not hold. They keep their own sources. Up to half of a hull or pour's bubbles are carried down, depending on depth. Shallow run-up whitens the surface directly. These sources were tuned when foam lasted 1.154 s. We scale them by 1.154/1.75 to keep the same steady coverage. The bubbles they carry down fill at most one packed layer. Without that limit the pool under Fern Falls became a flat white sheet.

## Rising and bursting

Radii run from 0.5 to 5 mm, split at 2 mm. Balancing drag and buoyancy at the middle of each class gives 0.18 m/s for fine bubbles and 0.30 m/s for coarse ones. The fine class holds 60% of the projected area. Bubbles travel half the water depth, up to 0.25 m, so a deep pool stays cloudy for a second or two while a shallow riffle clears almost at once.

Loads are measured in layers. One layer of these bubbles, packed flat, holds 2.36 mm of air. The rise and burst steps have an exact solution over a frame, so bubbles that surface early in a long frame can also burst before it ends. Three quarters of the arriving bubbles join the raft and the rest burst or merge as they arrive. That share is a chosen value. In the churn test the foam at 30 and 480 Hz agrees within 6% at moderate churn and 10% at full load.

## On screen

The resident backend keeps foam in the SurfaceHistory texture and the two bubble loads in EntrainedAir, an RG16F texture. Both advect on the GPU. [BubbleScatter.hlsl](../Tools/BubbleScatter.hlsl) turns the load into extra scattering in the water body. Geometric optics gives twice the projected area. Bubbles throw most of that forward, with an asymmetry near 0.85, and Single Layer Water models one scattering event at 0.24. We scale by 0.0887 so both send the same light straight back. Noise that drifts with the current gathers the load into clouds about 27 cm and 8 cm across, and fades to the mean load once a pixel cannot resolve them. The clouds fade on steep faces. A smooth wave squeezes the flow as it steepens and the source cannot tell this from turbulence, which turned sunset crests muddy. The **BubbleScatter** scalar on the water material scales the clouds seen from above, and 0 hides them.

The top 3 cm of an eddy keeps turning over, so bubbles there already break the surface. [Foam.hlsl](../Tools/Foam.hlsl) draws that share as foam, half of the load in deep water and all of it in a thin film, and leaves the rest to the cloud. A rolling front therefore turns white before its raft has formed. The shader also draws individual rims once a pixel covers less than about 1.6 mm. Outlines soften with the pixel footprint, so rafts at a grazing angle keep smooth edges. From below, only the raft tints the view. The clouds do not appear there.

The [portable surface](Portable.md) runs the same bubble model on the CPU and shows the foam it produces. Vertex alpha combines the raft with the bubbles that already break the surface. There is no spare vertex channel for the rest of the load, so it does not draw the clouds. Set `OpenWater.PortableFoam 0` to look through the foam while the simulation keeps running.

## Limits

- Foam is a covered fraction. It has no thickness, stiffness or cohesion, and rafts cannot pile up or cling to a rock.
- Bubbles do not push the water. There is no buoyant plume or change in density.
- The cloud's scattering is spread evenly over the whole depth, so deep water looks slightly cloudier near the bed than it should.
- The eddy size, entrainment depth, speed fade, 0.18 rotation weight, raft share, 3 cm surface share and 0.85 asymmetry are chosen values. We have not calibrated them against measured air fractions.

## Check it

Run `./Tools/test.ps1` for the CPU model. It checks the threshold, that larger bubbles rise faster, that calm water stays clear, and a 30 Hz run against 480 Hz. `python Tests/test_metrics.py` compares the shader's constants with the values derived here. `./Tools/lab.ps1 Test` reads the bubble texture back from the GPU and checks that coarse bubbles surface first. Search `build/automation.log` for `Crest bubbles`.

To see it, run `./Tools/creek.ps1 Play -Scene Falls` and look into the plunge pool.
