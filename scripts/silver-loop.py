#!/usr/bin/env python3
"""Project a twisted elliptical tube into a standalone SVG."""
from math import cos, sin, tau, sqrt, exp, tanh, pi

COLS, ROWS = 208, 64


def turn(x, y, a):
    return x*cos(a)-y*sin(a), x*sin(a)+y*cos(a)


def center(t):
    r = 1.56 + .25*cos(3*t-.42) + .08*cos(6*t)
    return r*cos(t), .78*r*sin(t), .44*sin(2*t-.38)+.21*cos(3*t)


def unit(v):
    n = sqrt(sum(i*i for i in v))
    return tuple(i/n for i in v)


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def surface(t, s):
    c = center(t)
    a, b = center(t-.001), center(t+.001)
    tangent = unit(tuple(j-i for i, j in zip(a,b)))
    radial = unit(cross(tangent,(0,0,1)))
    up = cross(radial,tangent)
    u, v = turn(.32*cos(s), (.18+.05*cos(3*t))*sin(s), .75*sin(t)+t)
    x, y, z = (p+i*u+j*v for p,i,j in zip(c,radial,up))
    y,z = turn(y,z,.44)
    x,z = turn(x,z,-.20)
    x,y = turn(x,y,.23)
    return x,y,z


def project(p):
    x,y,z=p
    f=182/(1-.10*z)
    return 434+x*f, 335-y*f


def color(points):
    a,b,c,_=points
    nx,ny,nz=unit(cross(tuple(j-i for i,j in zip(a,b)),tuple(j-i for i,j in zip(a,c))))
    x,y,z=(sum(c[k] for c in points)/4 for k in range(3))
    vx,vy,vz=unit((-x*.10,-y*.10,1-z*.10))
    q=2*(nx*vx+ny*vy+nz*vz)
    X,Y,Z=q*nx-vx,q*ny-vy,q*nz-vz
    Y+=.105*sin(3*X+Z*2)+.08*y
    # Studio environment: dark horizon, white sweep, two narrow strip boxes.
    shade=.48+.31*tanh(17*(Y-.08))+.12*Y
    shade+=.34*exp(-((Y+.48)*4)**2)-.13*exp(-((Y+.15)*18)**2)
    shade+=.39*exp(-((Y-.022)*24)**2)+.28*exp(-((Y+.30)*23)**2)
    shade+=.25*exp(-((X+.47)*13)**2)+.16*exp(-((X-.72)*20)**2)
    shade-=.09*exp(-((Y-.42)*12)**2)*exp(-((X+.28)*2)**2)
    shade+=z*.042
    g=round(255*min(.985,max(.10,shade)))
    return '#%02x%02x%02x' % (max(0,g-4),g,min(255,g+6))


print('''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 880 740" width="880" height="740">
<title>Folded chrome loop</title>
<defs>
  <radialGradient id="shade"><stop stop-color="#263045" stop-opacity=".39"/><stop offset=".48" stop-color="#687184" stop-opacity=".18"/><stop offset="1" stop-color="#8894a8" stop-opacity="0"/></radialGradient>
  <linearGradient id="grid" x1="0" y1="0" x2="0" y2="1" gradientUnits="objectBoundingBox"><stop stop-color="#a2aab5" stop-opacity="0"/><stop offset=".7" stop-color="#a2aab5" stop-opacity=".55"/><stop offset="1" stop-color="#a2aab5" stop-opacity=".14"/></linearGradient>
  <linearGradient id="plate" x1="0" y1="0" x2=".4" y2="1" gradientUnits="objectBoundingBox"><stop stop-color="#fff" stop-opacity="0"/><stop offset="1" stop-color="#e3e7ed" stop-opacity=".68"/></linearGradient>
  <clipPath id="bounds"><path d="M0 464H880V736H0Z"/></clipPath>
</defs>
<g clip-path="url(#bounds)">
<path fill="url(#plate)" d="M0 469H880V740H0Z"/>
<path fill="none" stroke="url(#grid)" stroke-width=".8" d="''',end='')
for i in range(-8,9):
    print(f'M{438+i*22} 475L{438+i*118} 740',end='')
for y in (484,502,523,548,577,612,651,696,737):
    print(f'M0 {y}H880',end='')
print('''"/>
<ellipse cx="450" cy="595" rx="319" ry="66" fill="url(#shade)" transform="rotate(-8 450 595)"/>
</g>''')
p=[ [surface(tau*i/COLS,tau*j/ROWS) for j in range(ROWS)] for i in range(COLS)]
faces=[]
for i in range(COLS):
    for j in range(ROWS):
        n,m=(i+1)%COLS,(j+1)%ROWS
        points=p[i][j],p[i][m],p[n][m],p[n][j]
        v=list(map(project,points))
        if (v[1][0]-v[0][0])*(v[2][1]-v[0][1])-(v[1][1]-v[0][1])*(v[2][0]-v[0][0]) <= 0:
            faces.append((sum(q[2] for q in points), color(points), 'M'+' '.join(f'{x:.1f},{y:.1f}' for x,y in v)+'Z'))
print('<g stroke-width=".65" stroke-linejoin="round">')
for _, c, path in sorted(faces):
    print(f'<path fill="{c}" stroke="{c}" d="{path}"/>')
print('''</g>
<g fill="none" stroke="#939ba7" stroke-width="1" opacity=".8">
<path d="M72 153h22m-11-11v22m674 343h20m-10-10v20M118 555h42m-42 0v-30"/>
<circle cx="767" cy="507" r="17"/>
</g></svg>''')
