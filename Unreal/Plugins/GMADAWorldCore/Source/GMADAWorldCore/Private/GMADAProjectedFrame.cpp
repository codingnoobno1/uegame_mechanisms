#include "GMADAProjectedFrame.h"

#include <cmath>

namespace GMADAUtm
{
	constexpr double A = 6378137.0;
	constexpr double F = 1.0 / 298.257223563;
	constexpr double K0 = 0.9996;
	constexpr double FalseEasting = 500000.0;
	constexpr double FalseNorthingSouth = 10000000.0;

	struct FSeries
	{
		double N, AA, Alpha[3], Beta[3], Delta[3];

		FSeries()
		{
			N = F / (2.0 - F);
			const double N2 = N * N, N3 = N2 * N;
			AA = A / (1.0 + N) * (1.0 + N2 / 4.0 + N2 * N2 / 64.0);
			Alpha[0] = N / 2.0 - 2.0 * N2 / 3.0 + 5.0 * N3 / 16.0;
			Alpha[1] = 13.0 * N2 / 48.0 - 3.0 * N3 / 5.0;
			Alpha[2] = 61.0 * N3 / 240.0;
			Beta[0] = N / 2.0 - 2.0 * N2 / 3.0 + 37.0 * N3 / 96.0;
			Beta[1] = N2 / 48.0 + N3 / 15.0;
			Beta[2] = 17.0 * N3 / 480.0;
			Delta[0] = 2.0 * N - 2.0 * N2 / 3.0 - 2.0 * N3;
			Delta[1] = 7.0 * N2 / 3.0 - 8.0 * N3 / 5.0;
			Delta[2] = 56.0 * N3 / 15.0;
		}
	};

	const FSeries& Series()
	{
		static const FSeries S;
		return S;
	}

	double CentralMeridianDeg(int32 Zone) { return Zone * 6.0 - 183.0; }
}

FVector3d FGMADAProjectedFrame::ToWorldCm(const FVector3d& ProjectedMetres) const
{
	const FVector3d Local = ProjectedMetres - OriginMetres;
	return FVector3d(Local.X, -Local.Y, Local.Z) * 100.0;
}

FVector3d FGMADAProjectedFrame::ToProjectedMetres(const FVector3d& WorldCm) const
{
	return OriginMetres + FVector3d(WorldCm.X, -WorldCm.Y, WorldCm.Z) * 0.01;
}

bool FGMADAProjectedFrame::IsValid() const
{
	return FMath::IsFinite(OriginMetres.X) && FMath::IsFinite(OriginMetres.Y)
		&& OriginMetres.X > 100000.0 && OriginMetres.X < 900000.0
		&& OriginMetres.Y > 0.0 && OriginMetres.Y < 10000000.0
		&& UtmZone >= 1 && UtmZone <= 60;
}

bool FGMADAProjectedFrame::GeodeticToUtm(double LatitudeDeg, double LongitudeDeg, int32 Zone, bool bNorth, double& OutEasting, double& OutNorthing)
{
	using namespace GMADAUtm;
	const double DLon = LongitudeDeg - CentralMeridianDeg(Zone);
	if (!FMath::IsFinite(LatitudeDeg) || !FMath::IsFinite(LongitudeDeg) || FMath::Abs(LatitudeDeg) > 80.0 || FMath::Abs(DLon) > 9.0)
	{
		return false;
	}
	const FSeries& S = Series();
	const double Phi = FMath::DegreesToRadians(LatitudeDeg);
	const double Lam = FMath::DegreesToRadians(DLon);
	const double C = 2.0 * FMath::Sqrt(S.N) / (1.0 + S.N);
	const double T = FMath::Sinh(std::atanh(FMath::Sin(Phi)) - C * std::atanh(C * FMath::Sin(Phi)));
	const double Xi = FMath::Atan2(T, FMath::Cos(Lam));
	const double Eta = std::atanh(FMath::Sin(Lam) / FMath::Sqrt(1.0 + T * T));
	double SumE = Eta, SumN = Xi;
	for (int32 J = 0; J < 3; ++J)
	{
		const double K = 2.0 * (J + 1);
		SumE += S.Alpha[J] * FMath::Cos(K * Xi) * FMath::Sinh(K * Eta);
		SumN += S.Alpha[J] * FMath::Sin(K * Xi) * FMath::Cosh(K * Eta);
	}
	OutEasting = FalseEasting + K0 * S.AA * SumE;
	OutNorthing = (bNorth ? 0.0 : FalseNorthingSouth) + K0 * S.AA * SumN;
	return true;
}

bool FGMADAProjectedFrame::UtmToGeodetic(double Easting, double Northing, int32 Zone, bool bNorth, double& OutLatitudeDeg, double& OutLongitudeDeg)
{
	using namespace GMADAUtm;
	if (!FMath::IsFinite(Easting) || !FMath::IsFinite(Northing) || Zone < 1 || Zone > 60)
	{
		return false;
	}
	const FSeries& S = Series();
	const double Xi = (Northing - (bNorth ? 0.0 : FalseNorthingSouth)) / (K0 * S.AA);
	const double Eta = (Easting - FalseEasting) / (K0 * S.AA);
	double XiP = Xi, EtaP = Eta;
	for (int32 J = 0; J < 3; ++J)
	{
		const double K = 2.0 * (J + 1);
		XiP -= S.Beta[J] * FMath::Sin(K * Xi) * FMath::Cosh(K * Eta);
		EtaP -= S.Beta[J] * FMath::Cos(K * Xi) * FMath::Sinh(K * Eta);
	}
	const double Chi = FMath::Asin(FMath::Sin(XiP) / FMath::Cosh(EtaP));
	double Phi = Chi;
	for (int32 J = 0; J < 3; ++J)
	{
		Phi += S.Delta[J] * FMath::Sin(2.0 * (J + 1) * Chi);
	}
	OutLatitudeDeg = FMath::RadiansToDegrees(Phi);
	OutLongitudeDeg = CentralMeridianDeg(Zone) + FMath::RadiansToDegrees(FMath::Atan2(FMath::Sinh(EtaP), FMath::Cos(XiP)));
	return FMath::IsFinite(OutLatitudeDeg) && FMath::IsFinite(OutLongitudeDeg);
}
