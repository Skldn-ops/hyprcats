#define main app_main
#include "main.c"
#undef main
#include <assert.h>
int main(void){
    Json ws=json_tokener_parse("[{\"id\":1,\"windows\":3},{\"id\":2,\"windows\":1},{\"id\":4,\"windows\":1}]");
    assert(choose(ws,1)==3&&choose(ws,4)==5&&choose(ws,6)==3);
    json_object_put(ws);
    assert(relevant("openwindow>>")&&!relevant("windowtitle>>"));
    arrive(0);
    for(int i=1;i<=90;i++)advance(i/30.,1./30);
    Cat *c=cats;
    sprite(c,3);
    mx=round(c->x)+70;my=round(c->y)+82;
    assert(hit(mx,my)==0&&hit(0,0)<0);
    button(273,true,3);assert(c->mode==SLEEP);
    button(273,true,3);assert(c->mode==REST);
    for(int i=0;i<10;i++)motion(mx+(i%2?7:-7),my,3);
    assert(c->heart>3);
    button(1000,true,3);assert(c->flip>3);
    button(272,true,3);assert(held==0);
    motion(250,220,3.04);button(272,false,3.05);
    assert(held<0&&c->mode==AIR&&c->vx<0);
    for(int i=1;i<=90;i++)advance(3+i/30.,1./30);
    assert(c->y==floor_y());
    cats[1].x=c->x+50;rest(c,6);rest(cats+1,6);advance(6.1,.03);
    assert(c->mode==PLAY);
    arrive(0);
    for(int i=0;i<2400;i++){
        advance(i/30.,1./30);
        sprite(c,i/30.);
    }
    assert(c->mode==SLEEP);
    escape();advance(82,.05);assert(c->mode==EXITING);
    puts("OK");
}
