//========= Levye mod ===========================================================//
//
// Purpose: Portals opened where the thrown crowbar sticks.
//
//          Middle click while the crowbar is stuck opens a portal on that
//          surface and calls the crowbar back. The first one is blue, the
//          next orange, then each new one replaces the older of the two.
//          Walk, jump or fall into one and you come out of the other with
//          your speed and view turned to match.
//
//          Through each portal you see the other side: before the main view
//          the client renders the scene from behind the linked portal into a
//          texture, and the Portal shader maps it onto the oval.
//
//=============================================================================//

#ifndef LEVYE_PORTAL_H
#define LEVYE_PORTAL_H
#pragma once

#ifdef CLIENT_DLL
#define CLevyePortal C_LevyePortal
#endif

#define LEVYE_PORTAL_HALF_WIDTH		34.0f
#define LEVYE_PORTAL_HALF_HEIGHT	58.0f

enum
{
	LEVYE_PORTAL_BLUE = 0,
	LEVYE_PORTAL_ORANGE,
	LEVYE_PORTAL_COLORS
};

class CLevyePortal : public CBaseEntity
{
public:
	DECLARE_CLASS( CLevyePortal, CBaseEntity );
	DECLARE_NETWORKCLASS();

	CLevyePortal();
	virtual ~CLevyePortal();

	CLevyePortal	*GetLinked( void ) const { return m_hLinked.Get(); }
	int				GetColorIndex( void ) const { return m_nColorIndex; }

	// Forward points out of the surface, up along it, right = forward x up.
	void			GetBasis( Vector *pForward, Vector *pRight, Vector *pUp ) const;

	// Carry a point or a direction in through this portal and out of the linked one.
	Vector			TransformPoint( const Vector &vecPoint ) const;
	Vector			TransformDir( const Vector &vecDir ) const;

	// True if a point on the surface plane lies inside the oval (scale < 1 shrinks it).
	bool			IsInsideOval( const Vector &vecPoint, float flScale = 1.0f ) const;

	static int		GetPortalCount( void );
	static CLevyePortal *GetPortal( int i );

#ifdef CLIENT_DLL
	virtual void	OnDataChanged( DataUpdateType_t type );
	virtual void	ClientThink( void );
	virtual bool	ShouldDraw( void ) { return true; }
	virtual bool	IsTransparent( void ) { return false; }
	virtual int		DrawModel( int flags );
	virtual void	GetRenderBounds( Vector &mins, Vector &maxs );
	virtual ShadowType_t ShadowCastType( void ) { return SHADOWS_NONE; }
	virtual bool	ShouldReceiveProjectedTextures( int flags ) { return false; }

	// Which portal view texture this portal shows this frame (-1: none, draw it flat).
	int				m_iViewSlot;
#else
	static CLevyePortal *Create( CBaseEntity *pOwner, int nColor, const Vector &vecCenter, const QAngle &angles );

	virtual void	Spawn( void );
	virtual void	Precache( void );
	virtual int		UpdateTransmitState( void );

	void			SetLinked( CLevyePortal *pOther ) { m_hLinked = pOther; }

	// Close with a flash and go away.
	void			Fizzle( void );

	// Sends the player through if they are stepping, jumping or falling into it.
	bool			TryTeleportPlayer( CBasePlayer *pPlayer );
#endif

private:
	CNetworkHandle( CLevyePortal, m_hLinked );
	CNetworkVar( int, m_nColorIndex );
	CNetworkVar( float, m_flOpenTime );
};

#ifndef CLIENT_DLL
extern ConVar levye_portal_debug;

// Finds where a portal fits on the flat surface around vecHit, nudging it up to a few
// inches so it does not hang over an edge. vecUpHint orients floor and ceiling portals.
bool LevyePortal_FindPlacement( const Vector &vecHit, const Vector &vecNormal, const Vector &vecUpHint,
	CLevyePortal *pAvoid, Vector &vecCenter, QAngle &angles );

// Called after every player command on the server: walks the player through a portal.
void LevyePortal_PlayerPostThink( CBasePlayer *pPlayer );

// Called while a player's PVS is built: adds the space in front of the exit of every
// portal the player can see.
void LevyePortal_AddToPVS( const unsigned char *pvs, int pvssize );
#endif

#endif // LEVYE_PORTAL_H
