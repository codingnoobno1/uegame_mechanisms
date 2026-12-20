#include "TricityHighwaySpatialQuery.h"
#include "TricityCorridorPackage.h"

namespace
{
	constexpr double CmToM = 0.01;

	/** Minimum Euclidean distance in metres from PointCm to AABB BoxCm (0 if inside). */
	float PointToBoxDistM(const FVector& PointCm, const FBox& BoxCm)
	{
		if (!BoxCm.IsValid)
		{
			return TNumericLimits<float>::Max();
		}
		const FVector Clamped(
			FMath::Clamp(PointCm.X, BoxCm.Min.X, BoxCm.Max.X),
			FMath::Clamp(PointCm.Y, BoxCm.Min.Y, BoxCm.Max.Y),
			FMath::Clamp(PointCm.Z, BoxCm.Min.Z, BoxCm.Max.Z));
		return static_cast<float>(FVector::Dist(PointCm, Clamped) * CmToM);
	}

	/** Minimum 2D Euclidean distance in metres from PointCm to AABB BoxCm. */
	float PointToBoxDist2DM(const FVector& PointCm, const FBox& BoxCm)
	{
		if (!BoxCm.IsValid)
		{
			return TNumericLimits<float>::Max();
		}
		const double CX = FMath::Clamp(PointCm.X, BoxCm.Min.X, BoxCm.Max.X);
		const double CY = FMath::Clamp(PointCm.Y, BoxCm.Min.Y, BoxCm.Max.Y);
		return static_cast<float>(FMath::Sqrt(FMath::Square(PointCm.X - CX) + FMath::Square(PointCm.Y - CY)) * CmToM);
	}

	bool IsFinerRLOD(ETricityRoadLOD Candidate, ETricityRoadLOD Existing)
	{
		if (Candidate == ETricityRoadLOD::None)
		{
			return false;
		}
		if (Existing == ETricityRoadLOD::None)
		{
			return true;
		}
		return static_cast<uint8>(Candidate) < static_cast<uint8>(Existing);
	}
}

float FTricityHighwaySpatialQuery::ComputeCollisionAheadM(float SpeedMps, const FTricityHighwayStreamingPolicy& Policy)
{
	const float Raw = Policy.CollisionMinAheadM + FMath::Max(0.0f, SpeedMps) * Policy.CollisionLookaheadSeconds;
	return FMath::Clamp(Raw, Policy.CollisionMinAheadM, Policy.CollisionMaxAheadM);
}

ETricityRoadLOD FTricityHighwaySpatialQuery::SelectRLODForDistance(
	float EffectiveDistanceM,
	ETricityRoadLOD PreviousRLOD,
	const FTricityHighwayStreamingPolicy& Policy)
{
	const float H = FMath::Max(0.0f, Policy.HysteresisMarginM);
	const float R0 = Policy.RLOD0MaxDistanceM + (PreviousRLOD == ETricityRoadLOD::RLOD0 ? H : 0.0f);
	const float R1 = Policy.RLOD1MaxDistanceM + (PreviousRLOD <= ETricityRoadLOD::RLOD1 && PreviousRLOD != ETricityRoadLOD::None ? H : 0.0f);
	const float R2 = Policy.RLOD2MaxDistanceM + (PreviousRLOD <= ETricityRoadLOD::RLOD2 && PreviousRLOD != ETricityRoadLOD::None ? H : 0.0f);
	const float R3 = Policy.RLOD3MaxDistanceM + (PreviousRLOD <= ETricityRoadLOD::RLOD3 && PreviousRLOD != ETricityRoadLOD::None ? H : 0.0f);
	const float R4 = Policy.RLOD4MaxDistanceM + (PreviousRLOD <= ETricityRoadLOD::RLOD4 && PreviousRLOD != ETricityRoadLOD::None ? H : 0.0f);

	if (EffectiveDistanceM <= R0) return ETricityRoadLOD::RLOD0;
	if (EffectiveDistanceM <= R1) return ETricityRoadLOD::RLOD1;
	if (EffectiveDistanceM <= R2) return ETricityRoadLOD::RLOD2;
	if (EffectiveDistanceM <= R3) return ETricityRoadLOD::RLOD3;
	if (EffectiveDistanceM <= R4) return ETricityRoadLOD::RLOD4;
	return ETricityRoadLOD::None;
}

FTricitySourceCorridorProjection FTricityHighwaySpatialQuery::ProjectSourceToPackage(
	const UTricityCorridorPackage& Package,
	const FTricityHighwayStreamingSource& Source,
	const FTricityHighwayStreamingPolicy& Policy)
{
	FTricitySourceCorridorProjection Best;
	const float SpeedMps = static_cast<float>(Source.VelocityCmPerSec.Size2D() * CmToM);
	Best.SpeedMps = SpeedMps;
	Best.CollisionAheadM = ComputeCollisionAheadM(SpeedMps, Policy);

	FVector MoveDir = Source.VelocityCmPerSec.SizeSquared2D() > 10000.0 // > 1 m/s
		? Source.VelocityCmPerSec.GetSafeNormal2D()
		: Source.ForwardDir.GetSafeNormal2D();
	if (MoveDir.IsNearlyZero())
	{
		MoveDir = FVector::ForwardVector;
	}

	double BestScore = TNumericLimits<double>::Max();

	for (const FTricityCarriagewayTrack& Track : Package.Carriageways)
	{
		if (Track.Stations.Num() < 2)
		{
			continue;
		}
		// Fast AABB reject with generous margin
		const float BoxDistM = PointToBoxDist2DM(Source.WorldLocationCm, Track.Bounds);
		if (BoxDistM > Best.LateralDistanceM + 100.0f && BoxDistM > Policy.CollisionLateralRadiusM * 2.0f)
		{
			continue;
		}

		for (int32 i = 0; i + 1 < Track.Stations.Num(); ++i)
		{
			const FTricityCarriagewayStation& A = Track.Stations[i];
			const FTricityCarriagewayStation& B = Track.Stations[i + 1];
			const FVector AB = B.PositionWorldCm - A.PositionWorldCm;
			const double LenSq = AB.SizeSquared2D();
			if (LenSq < 1.0)
			{
				continue;
			}
			const double T = FMath::Clamp(
				((Source.WorldLocationCm.X - A.PositionWorldCm.X) * AB.X +
				 (Source.WorldLocationCm.Y - A.PositionWorldCm.Y) * AB.Y) / LenSq,
				0.0, 1.0);
			const FVector Closest = A.PositionWorldCm + AB * T;
			const double DistM = FVector::Dist2D(Source.WorldLocationCm, Closest) * CmToM;

			const FVector SegDir = AB.GetSafeNormal2D();
			const float Align = static_cast<float>(FVector::DotProduct(MoveDir, SegDir));

			// Slight preference (up to 6 m) for the carriageway aligned with travel direction on divided highways
			const double Score = DistM - (Track.bOneWay ? static_cast<double>(Align) * 6.0 : 0.0);
			if (Score < BestScore)
			{
				BestScore = Score;
				Best.NearestCarriagewayId = Track.CarriagewayId;
				Best.ChainageM = FMath::Lerp(A.ChainageM, B.ChainageM, static_cast<float>(T));
				Best.LateralDistanceM = static_cast<float>(DistM);
				Best.HeadingAlignment = Align;
				Best.bOnCorridor = (DistM <= Policy.CollisionLateralRadiusM);
			}
		}
	}

	return Best;
}

void FTricityHighwaySpatialQuery::EvaluatePackageDemand(
	const UTricityCorridorPackage& Package,
	const TArray<FTricityHighwayStreamingSource>& Sources,
	const FTricityHighwayStreamingPolicy& Policy,
	const TArray<ETricityRoadLOD>& PreviousVisualRLODs,
	int32 ForcedRLOD,
	TArray<FTricityChunkDemand>& OutDemands,
	TArray<FTricitySourceCorridorProjection>* OutProjections)
{
	const int32 NumChunks = Package.Chunks.Num();
	OutDemands.SetNum(NumChunks);
	for (FTricityChunkDemand& D : OutDemands)
	{
		D = FTricityChunkDemand();
	}

	TArray<FTricitySourceCorridorProjection> LocalProjections;
	LocalProjections.Reserve(Sources.Num());
	for (const FTricityHighwayStreamingSource& Src : Sources)
	{
		LocalProjections.Add(ProjectSourceToPackage(Package, Src, Policy));
	}
	if (OutProjections)
	{
		*OutProjections = LocalProjections;
	}

	if (Sources.IsEmpty() || NumChunks == 0)
	{
		return;
	}

	for (int32 ChunkIdx = 0; ChunkIdx < NumChunks; ++ChunkIdx)
	{
		const FTricityCorridorChunkRecord& Chunk = Package.Chunks[ChunkIdx];
		const ETricityRoadLOD PrevRLOD = PreviousVisualRLODs.IsValidIndex(ChunkIdx)
			? PreviousVisualRLODs[ChunkIdx]
			: ETricityRoadLOD::None;

		FTricityChunkDemand& Demand = OutDemands[ChunkIdx];

		for (int32 SrcIdx = 0; SrcIdx < Sources.Num(); ++SrcIdx)
		{
			const FTricityHighwayStreamingSource& Src = Sources[SrcIdx];
			const FTricitySourceCorridorProjection& Proj = LocalProjections[SrcIdx];

			const float Dist3DM = PointToBoxDistM(Src.WorldLocationCm, Chunk.Bounds);
			Demand.MinDistanceM = FMath::Min(Demand.MinDistanceM, Dist3DM);

			// Direction-aware velocity lookahead point (cm) for off-track approach & fast visual pre-warming
			const float SpeedMps = Proj.SpeedMps;
			FVector MoveDir = Src.VelocityCmPerSec.SizeSquared2D() > 10000.0
				? Src.VelocityCmPerSec.GetSafeNormal2D()
				: Src.ForwardDir.GetSafeNormal2D();
			if (MoveDir.IsNearlyZero())
			{
				MoveDir = FVector::ForwardVector;
			}

			const float CollisionAheadM = Proj.CollisionAheadM;
			const float VisualAheadM = FMath::Min(Policy.CollisionMaxAheadM, SpeedMps * Policy.VisualLookaheadSeconds);
			const FVector ColLeadPointCm = Src.WorldLocationCm + MoveDir * (CollisionAheadM * 50.0f); // midpoint of lookahead segment
			const FVector ColTipPointCm = Src.WorldLocationCm + MoveDir * (CollisionAheadM * 100.0f);
			const FVector VisLeadPointCm = Src.WorldLocationCm + MoveDir * (VisualAheadM * 100.0f);

			// ---- 1. Collision-First Demand (ONLY for gameplay chunks that own a CollisionMesh) ----
			if (Src.bRequireCollision && Chunk.HasCollision())
			{
				bool bColHit = false;
				bool bColLock = false;
				float ColPrio = 0.0f;

				// Hard local safety lock radius: NEVER unload collision underneath or immediately around a player/vehicle
				if (Dist3DM <= Policy.CollisionLockRadiusM)
				{
					bColHit = true;
					bColLock = true;
					ColPrio = 1000.0f - Dist3DM;
				}
				else if (Dist3DM <= Policy.CollisionLateralRadiusM)
				{
					bColHit = true;
					ColPrio = 800.0f - Dist3DM;
				}

				// Directional chainage lookahead along the corridor when source is on the corridor
				if (Proj.bOnCorridor)
				{
					// Match same carriageway OR parallel corridor carriageway/service road within lateral band
					const bool bSameTrack = (Chunk.CarriagewayId == Proj.NearestCarriagewayId);
					const float AheadAlongTrack = (Proj.HeadingAlignment >= -0.25f) ? CollisionAheadM : Policy.CollisionBehindM;
					const float BehindAlongTrack = (Proj.HeadingAlignment <= 0.25f) ? CollisionAheadM : Policy.CollisionBehindM;

					if (bSameTrack)
					{
						const float WindowMin = Proj.ChainageM - BehindAlongTrack;
						const float WindowMax = Proj.ChainageM + AheadAlongTrack;
						if (Chunk.EndChainageM >= WindowMin && Chunk.StartChainageM <= WindowMax)
						{
							bColHit = true;
							const float AlongDist = FMath::Max(0.0f,
								FMath::Max(Chunk.StartChainageM - Proj.ChainageM, Proj.ChainageM - Chunk.EndChainageM));
							ColPrio = FMath::Max(ColPrio, 950.0f - AlongDist * 0.5f);
						}
					}
					else
					{
						// Adjacent carriageway / service road / ramp / junction inside the forward corridor sweep
						const float DistLead = PointToBoxDist2DM(ColLeadPointCm, Chunk.Bounds);
						const float DistTip = PointToBoxDist2DM(ColTipPointCm, Chunk.Bounds);
						const float SweepRadius = FMath::Max(Policy.CollisionLateralRadiusM, CollisionAheadM * 0.45f);
						if (DistLead <= SweepRadius || DistTip <= Policy.CollisionLateralRadiusM)
						{
							bColHit = true;
							ColPrio = FMath::Max(ColPrio, 850.0f - FMath::Min(DistLead, DistTip) * 0.5f);
						}
					}
				}
				else
				{
					// Approaching the corridor from an ordinary road: predictive velocity cone check
					const float DistLead = PointToBoxDist2DM(ColLeadPointCm, Chunk.Bounds);
					const float DistTip = PointToBoxDist2DM(ColTipPointCm, Chunk.Bounds);
					if (DistLead <= Policy.CollisionLateralRadiusM || DistTip <= Policy.CollisionLateralRadiusM)
					{
						bColHit = true;
						ColPrio = FMath::Max(ColPrio, 820.0f - FMath::Min(DistLead, DistTip) * 0.5f);
					}
				}

				if (bColHit)
				{
					Demand.bNeedCollision = true;
					Demand.bLockCollision = Demand.bLockCollision || bColLock;
					Demand.PriorityScore = FMath::Max(Demand.PriorityScore, ColPrio * Src.PriorityWeight);
				}
			}

			// ---- 2. Visual RLOD0-RLOD4 Demand (speed- & direction-aware effective distance) ----
			const float DistToVisLeadM = PointToBoxDistM(VisLeadPointCm, Chunk.Bounds);
			const float EffectiveVisDistM = FMath::Min(Dist3DM, DistToVisLeadM);

			ETricityRoadLOD BandRLOD = (ForcedRLOD >= 0 && ForcedRLOD <= 4)
				? static_cast<ETricityRoadLOD>(ForcedRLOD)
				: SelectRLODForDistance(EffectiveVisDistM, PrevRLOD, Policy);

			// Map distance band to which chunk tier renders it (avoid overlapping duplicate tiers!)
			ETricityRoadLOD ChunkVisualRLOD = ETricityRoadLOD::None;
			switch (Chunk.ChunkTier)
			{
			case ETricityRoadLOD::RLOD0:
				// 100 m gameplay chunks render RLOD0 (0..R0) and RLOD1 (R0..R1)
				if (BandRLOD == ETricityRoadLOD::RLOD0 || BandRLOD == ETricityRoadLOD::RLOD1)
				{
					ChunkVisualRLOD = BandRLOD;
				}
				break;
			case ETricityRoadLOD::RLOD2:
				// 500 m merged mid-range chunks render RLOD2
				if (BandRLOD == ETricityRoadLOD::RLOD2)
				{
					ChunkVisualRLOD = ETricityRoadLOD::RLOD2;
				}
				break;
			case ETricityRoadLOD::RLOD3:
				// 2 km merged district corridor chunks render RLOD3
				if (BandRLOD == ETricityRoadLOD::RLOD3)
				{
					ChunkVisualRLOD = ETricityRoadLOD::RLOD3;
				}
				break;
			case ETricityRoadLOD::RLOD4:
				// Full-corridor horizon silhouette renders at RLOD4 (and optionally as backdrop if forced)
				if (BandRLOD == ETricityRoadLOD::RLOD4 || ForcedRLOD == 4)
				{
					ChunkVisualRLOD = ETricityRoadLOD::RLOD4;
				}
				break;
			default:
				break;
			}

			if (IsFinerRLOD(ChunkVisualRLOD, Demand.DesiredVisualRLOD))
			{
				Demand.DesiredVisualRLOD = ChunkVisualRLOD;
				const float VisPrio = (500.0f - static_cast<float>(static_cast<uint8>(ChunkVisualRLOD)) * 90.0f) - EffectiveVisDistM * 0.05f;
				Demand.PriorityScore = FMath::Max(Demand.PriorityScore, FMath::Max(1.0f, VisPrio) * Src.PriorityWeight);
			}
		}
	}
}
