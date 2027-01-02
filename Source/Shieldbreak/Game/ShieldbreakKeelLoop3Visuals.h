#pragma once

class AShieldbreakArena;
class UMaterialInterface;
class UStaticMesh;

namespace ShieldbreakKeelLoop3Visuals
{
	/** Run once after each local layout build, including a server-directed Keel rebuild. */
	void Apply(AShieldbreakArena& Arena, UStaticMesh* Cube, UMaterialInterface* Surface);
}
