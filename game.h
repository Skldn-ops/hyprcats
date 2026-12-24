#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#define N 2
#define S 5
#define W 120
#define H 140
#define COLS (W/S)
#define ROWS (H/S)
enum state { REST, WALK, HELD, AIR, PLAY, SLEEP, EXITING, ENTER };
typedef struct {
    double x,y,vx,vy,until,nap,heart,flip,land,blink,stroke;
    int face,id;
    enum state mode;
    uint32_t pix[ROWS][COLS];
} Cat;
static Cat cats[N];
static int width=1280,height=720,held=-1;
static double mx,my,dx,dy,lastmove,playtime;
static bool leaving;
static double bound(double x,double lo,double hi){return fmax(lo,fmin(x,hi));}
static double floor_y(void){return fmax(0,height-H-6);}
static double limit(void){return fmax(0,width-W);}
static void rest(Cat *c,double t){
    c->mode=REST;c->vx=c->vy=0;c->until=t+3+rand()%7;
}
static void arrive(double t){
    held=-1; leaving=false; playtime=t+3;
    for(int i=0;i<N;i++){
        Cat *c=cats+i;
        *c=(Cat){.x=-W-i*(W+15),.y=floor_y(),.face=1,.mode=ENTER,.id=i,
                 .nap=t+45+15*i,.blink=t+2+i,.until=limit()*(i?.27:.51)};
    }
}
static void escape(void){
    held=-1;leaving=true;
    for(int i=0;i<N;i++){
        Cat *c=cats+i;
        c->mode=EXITING;c->face=1;c->flip=c->heart=0;
    }
}
static int hit(double x,double y){
    for(int i=N-1;i>=0;i--){
        Cat *c=cats+i;
        int a=floor((x-round(c->x))/S),b=floor((y-round(c->y))/S);
        if(a>=0&&a<COLS&&b>=0&&b<ROWS&&(c->pix[b][a]>>24))return i;
    }
    return -1;
}
static void motion(double x,double y,double t){
    double d=hypot(mx-x,my-y);
    mx=x;my=y;
    if(leaving)return;
    if(held>=0){
        Cat *c=cats+held;
        double nx=bound(x-dx,0,limit()),ny=bound(y-dy,0,floor_y());
        double dt=bound(t-lastmove,.005,.1);
        c->vx=bound(.55*c->vx+.45*(nx-c->x)/dt,-1450,1450);
        c->vy=bound(.55*c->vy+.45*(ny-c->y)/dt,-1050,1050);
        c->x=nx;c->y=ny;lastmove=t;
    }else{
        int i=hit(x,y);
        if(i<0)return;
        Cat *c=cats+i;
        if(c->mode!=REST&&c->mode!=WALK&&c->mode!=SLEEP)return;
        c->stroke+=fmin(12,d);
        if(c->stroke>54){
            c->stroke=0;rest(c,t);c->heart=t+1.15;c->nap=t+55;
        }
    }
}
static void button(int key,bool down,double t){
    if(leaving)return;
    if(key==272&&!down&&held>=0){
        Cat *c=cats+held;held=-1;
        if(t-lastmove>.10)c->vx=c->vy=0;
        c->mode=AIR;c->heart=t+.9;
        return;
    }
    int i=hit(mx,my);
    if(!down||i<0||held>=0)return;
    Cat *c=cats+i;
    c->nap=t+60;c->flip=0;
    if(key==272){
        dx=mx-c->x;dy=my-c->y;lastmove=t;held=i;
        c->vx=c->vy=0;c->mode=HELD;
    }else if(c->mode!=AIR&&c->mode!=ENTER){
        if(key==273){
            if(c->mode==SLEEP)rest(c,t);
            else {c->mode=SLEEP;c->heart=0;}
        }else if(key==1000){rest(c,t);c->flip=t+1.7;}
    }
}
static bool advance(double t,double dt){
    bool moving=false;
    for(int i=0;i<N;i++){
        Cat *c=cats+i;
        if(t>c->blink+.14)c->blink=t+2+rand()%5;
        if(c->mode!=HELD&&c->mode!=AIR)c->y=floor_y();
        switch(c->mode){
        case ENTER:
            c->x+=490*dt;
            if(c->x>=fmin(limit(),c->until)){c->x=fmin(limit(),c->until);rest(c,t);}
            break;
        case EXITING:c->x+=dt*(width+2*W)*2.8;break;
        case HELD:break;
        case AIR:
            c->vy+=2100*dt;c->x+=c->vx*dt;c->y+=c->vy*dt;
            if(c->x<0||c->x>limit()){c->vx*=-.55;c->x=bound(c->x,0,limit());}
            if(c->y<0){c->y=0;c->vy=fabs(c->vy)*.45;}
            if(c->y>=floor_y()){
                c->y=floor_y();c->land=t+.16;
                if(c->vy>550){c->vy*=-.25;c->vx*=.65;}
                else rest(c,t);
            }break;
        case PLAY:
            c->y-=fabs(sin((c->until-t)*7))*37;
            if(t>=c->until)rest(c,t);
            break;
        case WALK:
            c->x+=c->face*72*dt;
            if(t>=c->until||c->x<=0||c->x>=limit()){
                c->x=bound(c->x,0,limit());c->face*=-1;rest(c,t);
            }break;
        case REST:
            if(t>=c->nap)c->mode=SLEEP;
            else if(t>=c->until){c->mode=WALK;c->until=t+1.7;c->face=rand()%2?1:-1;}
            break;
        case SLEEP:break;
        }
        if(c->mode!=ENTER&&c->mode!=EXITING)c->x=bound(c->x,0,limit());
        moving|=(c->mode!=REST&&c->mode!=SLEEP)||c->heart>t||c->land>t||c->flip>t;
    }
    Cat *a=cats,*b=cats+1;
    if(t>playtime&&a->mode<=WALK&&b->mode<=WALK&&fabs(a->x-b->x)<105){
        int dir=a->x<b->x?1:-1;
        double mid=bound((a->x+b->x)/2,44,limit()-44);
        a->x=bound(mid-44*dir,0,limit());b->x=bound(mid+44*dir,0,limit());
        a->face=dir;b->face=-dir;
        a->mode=b->mode=PLAY;a->until=b->until=t+1.8;
        a->heart=b->heart=t+1.2;playtime=t+12;moving=true;
    }
    return moving;
}
#define INK 0xff302336
#define CREAM 0xfffff1d0
#define PINK 0xffff8c98
static void box(Cat *c,int x,int y,int w,int h,uint32_t color){
    for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++){
        int k=c->face>0?i:COLS-1-i;
        if(k>=0&&k<COLS&&j>=0&&j<ROWS)c->pix[j][k]=color;
    }
}
static void sprite(Cat *c,double t){
    memset(c->pix,0,sizeof c->pix);
    uint32_t f=c->id?0xff94a6cc:0xffffae50,d=c->id?0xff596993:0xffd87135;
    bool sleep=c->mode==SLEEP,up=c->flip>t,run=c->mode==WALK||c->mode==ENTER||c->mode==EXITING;
    int step=run?((int)(t*10)%2):0;
    int sway=c->mode==HELD?round(2*sin(t*9)):0;
    int y=12+step+(sleep?5:0)+(c->land>t?2:0)-(c->mode==HELD?3:0);
    int x=9;
    // Tail, body and paws
    for(int i=0;i<8;i++){
        int a=7-i/2-sin(i*.45)*2,b=24-i+(int)(sin(t*4)*i/4);
        if(sleep){a=4+i;b=24-i/4;}
        box(c,a-1,b-1,4,4,INK);box(c,a,b,2,2,i>5?CREAM:d);
    }
    if(sleep){box(c,3,19,12,8,INK);box(c,4,20,10,6,f);}
    box(c,4+sway,y+4,13,26-y-4,INK);box(c,5+sway,y+5,11,20-y,f);
    box(c,7+sway,y+6,3,2,d);box(c,11+sway,y+6,4,19-y,CREAM);
    for(int i=0;i<2;i++){
        int a=6+i*7+sway,b=24+(i?step:-step);
        if(up)b=21+i;
        if(c->mode==PLAY&&i){a+=4;b-=4;}
        box(c,a,b,5,3,INK);box(c,a+1,b+1,3,1,CREAM);
    }
    if(up){y=15;x=8;}
    // Ears, striped forehead and muzzle
    for(int i=0;i<2;i++){
        int a=x+i*8;
        box(c,a+i,y-3,2,4,INK);box(c,a,y-2,3,3,INK);
        box(c,a-i,y-1,4,2,INK);box(c,a+1,y-1,1,2,PINK);
    }
    box(c,x,y,11,9,INK);box(c,x-1,y+2,13,6,INK);
    box(c,x+1,y+1,9,7,f);box(c,x,y+2,11,5,f);
    for(int i=3;i<8;i+=2)box(c,x+i,y+1,1,2,d);
    bool closed=sleep||c->heart>t||t>=c->blink;
    for(int i=0;i<2;i++){
        box(c,x+2+6*i,y+4,closed?2:1,closed?1:2,INK);
        box(c,x+1+8*i,y+6,1,1,PINK);
    }
    box(c,x+4,y+6,3,2,CREAM);box(c,x+5,y+6,1,1,INK);
    if(sleep){
        box(c,5,24,12,3,INK);box(c,6,25,10,1,d);
        int h=8+((int)t%2);
        box(c,17,h,3,1,CREAM);box(c,18,h+1,1,1,CREAM);box(c,17,h+2,3,1,CREAM);
    }
    if(up){
        uint32_t tmp[ROWS][COLS];
        memcpy(tmp,c->pix,sizeof tmp);memset(c->pix,0,sizeof tmp);
        double angle=3.14159265*bound((1.7-(c->flip-t))/.28,0,1);
        if(c->flip-t<.28)angle=3.14159265*(c->flip-t)/.28;
        double co=cos(angle),si=sin(angle);
        for(int j=0;j<ROWS;j++)for(int i=0;i<COLS;i++){
            int u=round(11+(i-11)*co+(j-19)*si),v=round(19-(i-11)*si+(j-19)*co);
            if(u>=0&&u<COLS&&v>=0&&v<ROWS)c->pix[j][i]=tmp[v][u];
        }
    }
    if(c->heart>t){
        int h=round(3*(c->heart-t));
        for(int j=0;j<4;j++)for(int i=0;i<5;i++)
            if((j==0&&(i==1||i==3))||(j&&abs(i-2)<=3-j))
                box(c,12+i,h+j,1,1,0xffff4068);
    }
}
