#pragma once

class AShieldbreakArena;
class UMaterialInterface;
class UStaticMesh;

namespace ShieldbreakKeelLoop5Visuals
{
	/** Override existing slots once per local layout build, after Loop 3 has assigned the hull lights. */
	void Apply(AShieldbreakArena& Arena, UStaticMesh* Cube, UMaterialInterface* Surface);
}
