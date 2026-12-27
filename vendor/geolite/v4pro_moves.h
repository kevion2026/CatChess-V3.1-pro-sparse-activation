#pragma once
namespace v4moves {
struct MoveTargets{uint8_t count=0;v4lines::Dest dest[8]{};};
struct Tables {
    MoveTargets targets[2][8][90]{};
    Tables(){
        auto inside=[](int x,int y){return unsigned(x)<9 && unsigned(y)<10;};
        auto palace=[](int x,int y,int side){return x>=3 && x<=5 && (side==1?y>=7 && y<=9:y>=0 && y<=2);};
        for(int v=0;v<2;++v)for(int s=0;s<90;++s)for(int t:{1,2,3,4,7}){
            int side=v==0?1:-1,x=s%9,y=s/9;auto& list=targets[v][t][s];
            auto add=[&](int a,int b,int leg=90){if(inside(a,b))list.dest[list.count++]={uint8_t(b*9+a),uint8_t(leg)};};
            if(t==1){
                constexpr int dx[4]={0,0,1,-1},dy[4]={1,-1,0,0};
                for(int k=0;k<4;++k)if(palace(x+dx[k],y+dy[k],side))add(x+dx[k],y+dy[k]);
            }else if(t==2 || t==3){
                constexpr int dx[4]={1,1,-1,-1},dy[4]={1,-1,1,-1};
                for(int k=0;k<4;++k){int a=x+dx[k]*(t==3?2:1),b=y+dy[k]*(t==3?2:1);
                    if(!inside(a,b))continue;
                    if(t==2){if(palace(a,b,side))add(a,b);}
                    else if(side==1?b>=5:b<=4)add(a,b,(y+dy[k])*9+x+dx[k]);
                }
            }else if(t==4){
                constexpr int dx[8]={1,2,2,1,-1,-2,-2,-1},dy[8]={2,1,-1,-2,-2,-1,1,2};
                for(int k=0;k<8;++k)add(x+dx[k],y+dy[k],(y+(std::abs(dy[k])==2?dy[k]/2:0))*9+x+(std::abs(dx[k])==2?dx[k]/2:0));
            }else{add(x,y-side);if(side==1?y<=4:y>=5){add(x-1,y);add(x+1,y);}}
        }
    }
};
inline const Tables tables;
inline int generate(const int8_t* b,int side,int* out){
    int n=0;
    for(int s=0;s<90;++s){
        const int p=b[s];if(p*side<=0)continue;
        const int type=std::abs(p);
        if(type==5 || type==6){
            for(const auto& ray:v4lines::topology.rays[s]){
                bool screen=false;
                for(int i=0;i<ray.count;++i){int q=ray.squares[i],victim=b[q];
                    if(type==5){if(victim*side<=0)out[n++]=s*100+q;if(victim)break;}
                    else if(!victim){if(!screen)out[n++]=s*100+q;}
                    else if(!screen)screen=true;
                    else{if(victim*side<0)out[n++]=s*100+q;break;}
                }
            }
        }else{
            const auto& list=tables.targets[side==1?0:1][type][s];
            for(int i=0;i<list.count;++i){auto d=list.dest[i];if(b[d.square]*side<=0 && (d.blocker==90 || !b[d.blocker]))out[n++]=s*100+d.square;}
        }
    }
    return n;
}
}
