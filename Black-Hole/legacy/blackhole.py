"""
Created on the 30/11/26 by Adrian Cozma
The goal of this script is to experiment blachole and space time 
equations for later use in the cpp project.
"""
import numpy as np
import matplotlib.pyplot as plt
from typing import NamedTuple
from numba import njit, prange

# we will take the convention that G = c = 1

class Camera(NamedTuple):
    r0: float
    theta0: float
    sin_t0: float
    cos_t0: float
    sin2_t0: float
    cos2_t0: float
    Sigma0: float
    Delta0: float
    A0: float

@njit(fastmath=True)
def Delta(r, a, M):
    return r*r - 2*M*r + a*a 

@njit(fastmath=True)
def Sigma(r, a, theta):
    return r*r + a*a * np.cos(theta)**2

@njit(fastmath=True)
def F(Y, a, M, Q, E, Lz):
    t, r, theta, phi, vr, vtheta = Y
    
    # precomputations 
    sin_t = np.sin(theta)
    cos_t = np.cos(theta)
    sin2  = sin_t * sin_t
    delta = Delta(r, a, M)
    P     = E * (r*r + a*a) - a*Lz
    K     = Q + (Lz - a * E)*(Lz - a * E)
    
    # derivatives 
    dt_dtau     = ((r*r + a*a) * P)/delta - a * (a*E*sin2 - Lz)
    dr_dtau     = vr
    dtheta_dtau = vtheta
    dvr_dtau    = 2 * E * r * P - (r - M) * K
    
    if abs(sin_t) > 1e-6:
        dphi_dtau    = (a * P) / delta - (a * E - Lz / sin2)
        dvtheta_dtau = cos_t * sin_t * ((Lz * Lz) / (sin2 * sin2) - a*a*E*E)
    else:
        dphi_dtau    = (a * P) / delta - a * E
        dvtheta_dtau = -cos_t * sin_t * a*a*E*E
        
    return (dt_dtau, dr_dtau, dtheta_dtau, dphi_dtau, dvr_dtau, dvtheta_dtau)

@njit(fastmath=True)
def step_rk4(Y, h, a, M, Q, E, Lz):
    t, r, theta, phi, vr, vtheta = Y
    h2 = 0.5 * h
    h6 = h / 6.0
    
    k1 = F((t, r, theta, phi, vr, vtheta), a, M, Q, E, Lz)
    k2 = F((t + h2*k1[0], r + h2*k1[1], theta + h2*k1[2], phi + h2*k1[3], vr + h2*k1[4], vtheta + h2*k1[5]), a, M, Q, E, Lz)
    k3 = F((t + h2*k2[0], r + h2*k2[1], theta + h2*k2[2], phi + h2*k2[3], vr + h2*k2[4], vtheta + h2*k2[5]), a, M, Q, E, Lz)
    k4 = F((t + h*k3[0],  r + h*k3[1],  theta + h*k3[2],  phi + h*k3[3],  vr + h*k3[4],  vtheta + h*k3[5]),  a, M, Q, E, Lz)
    
    return (
        t      + h6 * (k1[0] + 2.0*k2[0] + 2.0*k3[0] + k4[0]),
        r      + h6 * (k1[1] + 2.0*k2[1] + 2.0*k3[1] + k4[1]),
        theta  + h6 * (k1[2] + 2.0*k2[2] + 2.0*k3[2] + k4[2]),
        phi    + h6 * (k1[3] + 2.0*k2[3] + 2.0*k3[3] + k4[3]),
        vr     + h6 * (k1[4] + 2.0*k2[4] + 2.0*k3[4] + k4[4]),
        vtheta + h6 * (k1[5] + 2.0*k2[5] + 2.0*k3[5] + k4[5])
    )

@njit(fastmath=True)
def init_cam(r0, theta0, a, M):
    sin_t0 = np.sin(theta0)
    cos_t0 = np.cos(theta0)
    sin2_t0 = sin_t0 * sin_t0
    cos2_t0 = cos_t0 * cos_t0
    
    Sigma0 = Sigma(r0, a, theta0)
    Delta0 = Delta(r0, a, M)
    A0 = (r0 * r0 + a*a)*(r0*r0 + a*a) - a*a * Delta0 * sin2_t0
    
    return Camera(
        r0=r0, theta0=theta0, 
        sin_t0=sin_t0, cos_t0=cos_t0, 
        sin2_t0=sin2_t0, cos2_t0=cos2_t0, 
        Sigma0=Sigma0, Delta0=Delta0, A0=A0
    )

@njit(fastmath=True)
def init_ray(x, y, d, cam, M, a):
    # Zamo for now
    norm = np.sqrt(x*x + y*y + d*d)
    nr = -d/norm
    ntheta = -y/norm
    nphi = x/norm
    
    # computing the three constants (E, Lz, Q)
    sqrt_Sigma0 = np.sqrt(cam.Sigma0)
    sqrt_Delta0 = np.sqrt(cam.Delta0)
    sqrt_A0 = np.sqrt(cam.A0)
    
    omega0 = (2.0 * M * a * cam.r0) / cam.A0
    Lz = (sqrt_A0 * cam.sin_t0 * nphi) / sqrt_Sigma0
    E  = np.sqrt((cam.Sigma0 * cam.Delta0) / cam.A0) - omega0 * Lz
    
    vtheta0 = sqrt_Sigma0 * ntheta
    # security to avoid division by 0
    polar_term = 0.0
    if np.abs(Lz) > 1e-8:
        polar_term = Lz * Lz / cam.sin2_t0
    
    Q = (vtheta0 * vtheta0) + cam.cos2_t0 * (polar_term - a*a * E*E)
        
    # computing initial velocities
    P0 = E * (cam.r0 * cam.r0 + a*a) - a*Lz
    K0 = Q + (Lz - a*E) * (Lz - a*E)
    R0 = P0 * P0 - cam.Delta0 * K0
    
    # max(0.0, R0) to avoid a crash sqrt(-1e-16)
    vr0 = np.sign(nr) * np.sqrt(max(0.0, R0))
    
    # final state vector
    Y0 = (0.0, cam.r0, cam.theta0, 0.0, vr0, vtheta0)
    
    return Y0, E, Lz, Q

@njit(fastmath=True)
def trace_ray(Y0, a, M, Q, E, Lz):
    Y = Y0
    
    # critical radii
    r_horizon = M + np.sqrt(M*M - a*a) # event horizon
    r_disk_in = 3.8 * M                # internal edge of accretion disk
    r_disk_out = 13.5 * M              # external edge of accretion disk
    r_escape = 30.0 * M                # sky limit
    
    h = 0.01					       # integration step (dtau)
    max_steps = 4000                   # max iterations per ray
    
    for _ in range(max_steps):
        prev_r = Y[1]
        prev_theta = Y[2]
        
        # simply reduce the step near the black hole
        step = h * max(prev_r / 10.0, 0.15)
        # and we take a RK4 step
        
        t, r, theta, phi, vr, vtheta = step_rk4(Y, step, a, M, Q, E, Lz)
        
        # Rebond propre aux pôles (theta = 0 et theta = pi)
        if theta < 0.0:
            theta = -theta
            phi += np.pi
            vtheta = -vtheta
        elif theta > np.pi:
            theta = 2.0 * np.pi - theta
            phi += np.pi
            vtheta = -vtheta
            
        Y = (t, r, theta, phi, vr, vtheta)
        
        # 1. Falling in the black hole (black)
        if r <= r_horizon * 1.02:
            return 0.0, 0.0, 0.0
            
        # 2. going through equatorial plane (theta = pi/2) -> accretion disk
        if (prev_theta - np.pi/2) * (theta - np.pi/2) <= 0:
            # linear interpolation
            t_cross = abs(prev_theta - np.pi/2) / (abs(prev_theta - np.pi/2) + abs(theta - np.pi/2) + 1e-12)
            r_cross = prev_r + t_cross * (r - prev_r)
            
            if r_disk_in <= r_cross <= r_disk_out:
                # orange yellow shade 
                rings = 0.6 + 0.4 * np.sin(r_cross * 3.5) * np.cos(r_cross * 1.2)
                intensity = (1.0 - (r_cross - r_disk_in) / (r_disk_out - r_disk_in)) * rings
                return 1.0, 0.4 + 0.6 * intensity, 0.1 * intensity
                
        # 3. infinity sky (checkerboard)
        if r > r_escape:
            phi = Y[3]
            grid = (int(np.floor(theta * 10)) + int(np.floor(phi * 10))) % 2
            if grid == 0:
                return 0.05, 0.05, 0.15
            else:
                return 0.1, 0.1, 0.25
                
    return 0.0, 0.0, 0.0 # if max iterations reached

@njit(parallel=True, fastmath=True)
def render(width, height, fov, d, cam, M, a):
    image = np.zeros((height, width, 3))
    aspect_ratio = width / height
    for j in prange(height):
        # y goes from +fov/2 (top) to -fov/2 (bottom)
        y = (0.5 - (j + 0.5) / height) * fov + 1e-7
        for i in range(width):
            # x goes from -fov/2 (left) to +fov/2 (right)
            x = ((i + 0.5) / width - 0.5) * fov * aspect_ratio

            Y0, E, Lz, Q = init_ray(x, y, d, cam, M, a)
            r_col, g_col, b_col = trace_ray(Y0, a, M, Q, E, Lz)
            image[j, i, 0] = r_col
            image[j, i, 1] = g_col
            image[j, i, 2] = b_col
    return image

def main():
    # Phy params
    M = 1.0
    a = 0.6
    
    # Cam
    r_cam = 15.0
    theta_cam = np.deg2rad(86.5)
    cam = init_cam(r_cam, theta_cam, a, M)
    
    # image resolution
    width, height = 1920, 1080
    
    # (FOV)
    fov = 0.9
    d = 1.0
    
    print("Rendering...")
    image = render(width, height, fov, d, cam, M, a)
    print("Rendering Finished!")
    
    # Affichage
    plt.figure(figsize=(16, 9))
    plt.imshow(np.clip(image, 0.0, 1.0), interpolation='nearest')
    plt.title(f"Kerr Black-Hole({width}x{height} px, a={a})")
    plt.axis('off')
    plt.imsave("Blackhole.png", np.clip(image, 0.0, 1.0))
    print("Image saved : Blackhole.png")

if __name__ == "__main__":
    main()
