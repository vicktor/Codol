// Pareja de microtiras en modo impar. Longitudes internas en um.
// Dominio derecho. Pared de simetria x=0 y plano y=0 a 0V. Conductor a 1V.
// Techo y lateral lejanos a 0V. Volumenes finitos, relajacion SOR.
// Ejemplo: c++ -O3 -std=c++17 impedancia.cpp -o z && ./z 160 240 4.1 3.8 5 1200
#include <iostream>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <algorithm>
using namespace std;
double capacitance(int width,int gap,double er,double mask,int h,int box){
 const int N=box/h+1;
 vector<double> u(N*N),dx(N*N),dy(N*N);
 vector<bool> fixed(N*N);
 const int left=round(.5*gap/h),right=round((.5*gap+width)/h);
 const int bot=round(99.4/h),top=round(134.4/h);
 auto eps=[&](double a,double b){
  if(b<bot)return er;
  if(b<bot+30.48/h||(a>left-15.24/h && a<right+15.24/h && b<top+15.24/h))return mask;
  return 1.;
 };
 for(int i=0;i<N-1;++i)for(int j=0;j<N-1;++j){
  int k=i*N+j;
  if(i>=left&&i<=right&&j>=bot&&j<=top){u[k]=1;fixed[k]=true;}
  dx[k]=.5*(eps(i+.5,j-.5)+eps(i+.5,j+.5));
  dy[k]=.5*(eps(i-.5,j+.5)+eps(i+.5,j+.5));
 }
 double relax=2./(1.+4./N);
 for(int count=0;count<20000;count++){
  double err=0;
  for(int i=1;i<N-1;i++)for(int j=1;j<N-1;j++){
   int k=i*N+j;
   if(fixed[k])continue;
   double a=dx[k],b=dx[k-N],c=dy[k],d=dy[k-1];
   double change=relax*((a*u[k+N]+b*u[k-N]+c*u[k+1]+d*u[k-1])/(a+b+c+d)-u[k]);
   err=max(err,abs(change));u[k]+=change;
  }
  if(err<1e-10)break;
  if(count==19999)abort();
 }
 double charge=0;
 for(int i=left;i<=right;i++)for(int j=bot;j<=top;j++){
  int k=i*N+j;
  charge+=dx[k]*(1-u[k+N])+dx[k-N]*(1-u[k-N])+dy[k]*(1-u[k+1])+dy[k-1]*(1-u[k-1]);
 }
 return 8.8541878128e-12*charge;
}
int main(int argc,char** argv){
 if(argc!=7){cerr<<"W_um S_um Dk Dk_mask mesh_um box_um\n";return 1;}
 int w=atoi(argv[1]),s=atoi(argv[2]),h=atoi(argv[5]),box=atoi(argv[6]);
 double er=atof(argv[3]),m=atof(argv[4]);
 if(h<1||h>10||box<500||box/h>1200||s<50||w<50||s/2.+w>box-100||er<1||m<1)return 2;
 double c0=capacitance(w,s,1.,1.,h,box),c=capacitance(w,s,er,m,h,box);
 cout<<w<<","<<s<<","<<er<<","<<m<<","<<h<<","<<box<<","<<1e12*c0<<","<<1e12*c<<","<<2./(299792458.*sqrt(c*c0))<<"\n";
}
