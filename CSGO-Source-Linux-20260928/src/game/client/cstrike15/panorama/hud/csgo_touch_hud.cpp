#include "cbase.h"
#include "csgo_touch_hud.h"
#include "usercmd.h"
#include "in_buttons.h"
#include "panorama/csgo_panorama.h"
#include "appframework/ilaunchermgr.h"
#include "tier0/memdbgon.h"

using namespace panorama;
namespace
{
CCSGO_TouchHud *s_touchHud = NULL;
IMobileInputSource *s_mobileInput = NULL;
unsigned int ButtonForControl( int control )
{
    static const unsigned int buttons[] = { 0, IN_ATTACK, IN_ATTACK2, IN_JUMP, IN_USE, IN_RELOAD };
    return control >= 0 && control < ARRAYSIZE(buttons) ? buttons[control] : 0;
}
}
REGISTER_PANEL2D_FACTORY( CCSGO_TouchHud, CSGOTouchHud );

void MobileTouchInitialize( CreateInterfaceFn factory )
{
#if defined( ANDROID )
    ILauncherMgr *launcher = factory ? static_cast<ILauncherMgr *>( factory( SDLMGR_INTERFACE_VERSION, NULL ) ) : NULL;
    s_mobileInput = launcher ? static_cast<IMobileInputSource *>( launcher->QueryInterface( MOBILE_INPUT_INTERFACE_VERSION ) ) : NULL;
    if ( s_touchHud ) s_touchHud->SetInputSource( s_mobileInput );
#else
    (void)factory;
#endif
}
void MobileTouchFrame() { if ( s_touchHud ) s_touchHud->Frame(); }
void MobileTouchMove( CUserCmd *cmd ) { if ( s_touchHud ) s_touchHud->Move( cmd ); }
unsigned int MobileTouchButtons() { return s_touchHud ? s_touchHud->Buttons() : 0; }

CCSGO_TouchHud::CCSGO_TouchHud( CPanel2D *parent, const char *id )
    : CPanel2D( parent, id ), m_input( s_mobileInput ), m_buttons( 0 ), m_moveX( 0 ), m_moveY( 0 ),
      m_lookX( 0 ), m_lookY( 0 ), m_enabled( false )
{
    memset( m_fingers, 0, sizeof( m_fingers ) );
    memset( m_buttonRefs, 0, sizeof( m_buttonRefs ) );
    s_touchHud = this;
    BLoadLayout( "file://{resources}/layout/hud/touch_controls.xml" );
}
CCSGO_TouchHud::~CCSGO_TouchHud()
{
    SetGameMode( false );
    if ( s_touchHud == this ) s_touchHud = NULL;
}
void CCSGO_TouchHud::ClearTouches()
{
    memset( m_fingers, 0, sizeof( m_fingers ) );
    memset( m_buttonRefs, 0, sizeof( m_buttonRefs ) );
    m_buttons = 0;
    m_moveX = m_moveY = m_lookX = m_lookY = 0;
}
void CCSGO_TouchHud::SetGameMode( bool enabled )
{
    if ( m_enabled == enabled ) return;
    ClearTouches();
    m_enabled = enabled;
    if ( m_input ) m_input->SetTouchMode( enabled ? MOBILE_TOUCH_GAME : MOBILE_TOUCH_UI );
}
int CCSGO_TouchHud::HitControl( float x, float y ) const
{
    if ( x >= .04f && x <= .32f && y >= .57f && y <= .93f ) return CONTROL_MOVE;
    if ( x >= .81f && x <= .94f && y >= .48f && y <= .72f ) return CONTROL_FIRE;
    if ( x >= .81f && x <= .91f && y >= .24f && y <= .44f ) return CONTROL_AIM;
    if ( x >= .57f && x <= .67f && y >= .78f && y <= .96f ) return CONTROL_JUMP;
    if ( x >= .40f && x <= .49f && y >= .08f && y <= .25f ) return CONTROL_USE;
    if ( x >= .62f && x <= .71f && y >= .08f && y <= .25f ) return CONTROL_RELOAD;
    if ( x >= .84f && x <= .93f && y >= .08f && y <= .25f ) return CONTROL_BUY;
    return CONTROL_LOOK;
}
void CCSGO_TouchHud::UpdateAxes()
{
    m_moveX = m_moveY = 0;
    for ( int i = 0; i < ARRAYSIZE(m_fingers); ++i )
    {
        const FingerState &f = m_fingers[i];
        if ( f.active && f.control == CONTROL_MOVE )
        {
            m_moveX = Clamp( (f.x - .18f) * 5.f, -1.f, 1.f );
            m_moveY = Clamp( (.75f - f.y) * 5.f, -1.f, 1.f );
            break;
        }
    }
}
void CCSGO_TouchHud::Frame()
{
    const bool inGame = engine->IsInGame();
    SetGameMode( inGame );
    SetVisible( inGame );
    if ( !inGame || !m_input ) return;

    MobileTouchEvent events[64];
    const int count = m_input->ReadTouches( events, ARRAYSIZE(events) );
    for ( int i = 0; i < count; ++i )
    {
        const MobileTouchEvent &e = events[i];
        if ( e.type == MOBILE_TOUCH_RESET )
        {
            ClearTouches();
            continue;
        }
        FingerState *f = NULL;
        for ( int n = 0; n < ARRAYSIZE(m_fingers); ++n )
            if ( m_fingers[n].active && m_fingers[n].id == e.finger ) { f = &m_fingers[n]; break; }

        if ( e.type == MOBILE_TOUCH_DOWN )
        {
            if ( f ) continue;
            for ( int n = 0; n < ARRAYSIZE(m_fingers); ++n )
                if ( !m_fingers[n].active ) { f = &m_fingers[n]; break; }
            if ( !f ) continue;
            f->active = true;
            f->id = e.finger;
            f->x = e.x;
            f->y = e.y;
            f->control = HitControl( e.x, e.y );
            if ( f->control >= CONTROL_FIRE && f->control <= CONTROL_RELOAD )
            {
                const int ref = f->control - CONTROL_FIRE;
                ++m_buttonRefs[ref];
                m_buttons |= ButtonForControl( f->control );
            }
            else if ( f->control == CONTROL_BUY )
                engine->ClientCmd_Unrestricted( "buymenu" );
        }
        if ( !f ) continue;
        if ( e.type == MOBILE_TOUCH_MOVE )
        {
            const float dx = e.x - f->x;
            const float dy = e.y - f->y;
            if ( f->control == CONTROL_LOOK || f->control == CONTROL_AIM )
            {
                m_lookX += dx;
                m_lookY += dy;
            }
            f->x = e.x;
            f->y = e.y;
        }
        if ( e.type == MOBILE_TOUCH_UP || e.type == MOBILE_TOUCH_CANCEL )
        {
            if ( f->control >= CONTROL_FIRE && f->control <= CONTROL_RELOAD )
            {
                const int ref = f->control - CONTROL_FIRE;
                if ( m_buttonRefs[ref] > 0 && --m_buttonRefs[ref] == 0 )
                    m_buttons &= ~ButtonForControl( f->control );
            }
            memset( f, 0, sizeof( *f ) );
            UpdateAxes();
        }
    }
}
void CCSGO_TouchHud::Move( CUserCmd *cmd )
{
    if ( !m_enabled || !cmd ) return;
    QAngle angles;
    engine->GetViewAngles( angles );
    angles[YAW] -= m_lookX * 240.f;
    angles[PITCH] = Clamp( angles[PITCH] + m_lookY * 240.f, -89.f, 89.f );
    cmd->viewangles[YAW] = angles[YAW];
    cmd->viewangles[PITCH] = angles[PITCH];
    engine->SetViewAngles( angles );
    cmd->sidemove += m_moveX * 450.f;
    cmd->forwardmove += m_moveY * 450.f;
    m_lookX = m_lookY = 0;
}
