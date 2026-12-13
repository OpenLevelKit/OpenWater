#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void AWaterLabHUD::CheckExchange()
{
    // Read the completed state once per simulated second in this test only.
    // The ocean is at -X. Integrating cell momenta gives a flow estimate on
    // either side of the sandbar, independent of the boundary volume ledger.
    if (Frames%30==0 && Frames<=1620)
    {
        if (!Domain->SyncWaterSnapshot())
        {
            UE_LOG(LogTemp,Error,TEXT("WaterLab: Failed to read inlet exchange"));
            FPlatformMisc::RequestExit(false);
            return;
        }
        const auto Info=Domain->GetWaterStats();
        const auto& Grid=Domain->GetGrid();
        auto Discharge=[&Grid](int32 Column)
        {
            double Q=0;
            for (int32 Y=0;Y<Grid.height;++Y)
                Q-=double(Grid.cells[Y*Grid.width+Column].qx)*Grid.dx;
            return Q;
        };
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Exchange frame=%d scheduled=%.8f seconds=%.8f level=%.8f pool=%.8f added=%.8f removed=%.8f error=%.8g river=%.8f sea=%.8f"),
            Frames,Info.ScheduledSeconds,Info.Seconds,Info.SeaLevelMetres,Info.Litres*.001,
            Info.AddedLitres*.001,Info.RemovedLitres*.001,Info.ErrorLitres*.001,
            Discharge(Grid.width*3/4),Discharge(Grid.width/4));
        // Alternate high and low stage over three tides.
        if (Frames%270==150)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
                FString::Printf(TEXT("InletSeries/Frame%04d.png"),Frames),false,false);
    }
    if (Frames>1630 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
}
