// Decode only bounded rectangles on the two cooked sheets. No filename,
// URL or material identifier in a map feature is ever passed to the engine.
const TArray<TSharedPtr<FJsonValue>>* Stack=nullptr;
if((*Row)->TryGetArrayField(TEXT("plates"),Stack)&&Stack&&Stack->Num()<=3){
    for(const auto& PlateStackEntry:*Stack){
        const TSharedPtr<FJsonObject>* Obj=nullptr;
        if(!PlateStackEntry.IsValid()||!PlateStackEntry->TryGetObject(Obj)||!Obj||!Obj->IsValid())continue;
        FPostedPlate Face;
        auto CopyText=[&](const TCHAR* Name,FString& Result){
            if((*Obj)->TryGetStringField(Name,Result)){
                Result=Result.Left(60);Result.ReplaceInline(TEXT("\n"),TEXT(" "));Result.ReplaceInline(TEXT("\r"),TEXT(" "));
            }
        };
        CopyText(TEXT("key"),Face.Key);if(Face.Key.IsEmpty())continue;
        const TArray<TSharedPtr<FJsonValue>>* Window=nullptr;
        if((*Obj)->TryGetArrayField(TEXT("face"),Window)&&Window){
            if(Window->Num()<7||Window->Num()>8)continue;
            double A[8]{};bool Valid=true;
            for(int32 I=0;I<Window->Num();++I){
                const auto& V=(*Window)[I];
                if(!V.IsValid()||!V->TryGetNumber(A[I])||!FMath::IsFinite(A[I])||A[I]<0.||A[I]>65535.||A[I]!=FMath::FloorToDouble(A[I])){Valid=false;break;}
            }
            if(!Valid||A[0]>1.||A[3]-A[1]<64.||A[4]-A[2]<64.||A[5]>11.||A[6]<12.||A[6]>540.)continue;
            Face.Sheet=int32(A[0]);Face.Outline=int32(A[5]);Face.bMirror=A[7]==1.;
            Face.Width=FMath::Min(A[6],Face.Sheet?310.:96.);
            Face.Height=FMath::Clamp(Face.Width*(A[4]-A[2])/(A[3]-A[1])*(Face.Sheet?2669./3776.:2906./3488.),10.,190.);
            Face.UV=FVector4(A[1]/65535.,A[2]/65535.,A[3]/65535.,A[4]/65535.);
        }else{
            CopyText(TEXT("layout"),Face.Layout);CopyText(TEXT("legend"),Face.Legend);
            CopyText(TEXT("translation"),Face.Translation);CopyText(TEXT("route"),Face.Route);
            CopyText(TEXT("sub"),Face.Sub);CopyText(TEXT("tone"),Face.Tone);CopyText(TEXT("direction"),Face.Direction);
            if(Face.Layout==TEXT("supplement")){Face.Width=64.;Face.Height=22.;}
            else if(Face.Layout==TEXT("lanes")){
                const int32 Count=Face.Legend.Len();
                bool Usable=Count>=2&&Count<=6;
                for(TCHAR Ch:Face.Legend)Usable&=(Ch>='1'&&Ch<='7');
                if(!Usable)continue;
                Face.Width=FMath::Min(134.,Count*33.+12.);
                Face.Height=74.;
            }
            else if(Face.Layout==TEXT("shield")){Face.Width=72.;Face.Height=Face.Key.StartsWith(TEXT("118-3"))?53.:68.;}
            else if(Face.Layout==TEXT("guide")||Face.Layout==TEXT("name")||Face.Layout==TEXT("message")){
                const bool Vertical=Face.Key==TEXT("114-2-B")||Face.Key==TEXT("119-C");
                Face.Width=Vertical?44.:Face.Layout==TEXT("name")?176.:246.;
                Face.Height=Vertical?168.:Face.Layout==TEXT("name")?78.:128.;
            }else if(Face.Layout!=TEXT("limit")&&Face.Layout!=TEXT("parking"))continue;
            if(Face.Legend.IsEmpty()&&Face.Layout!=TEXT("parking"))continue;
        }
        F.Plates.Add(MoveTemp(Face));
    }
}
