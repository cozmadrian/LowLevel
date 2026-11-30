"""
Created on the 30/11/26 by Adrian Cozma
The goal of this script is to experiment blachole and space time 
equations for later use in the cpp project.
"""
import numpy as np
import matplotlib.pyplot as plt

# we will take the convention that G = c = 1

M = 1.0 #mass of the black hole
a = 0.5 #rotation rate of the black hole <= M (unitless)
r_plus = M + np.sqrt(M*M - a*a) # event horizon radii

def Delta(r, a, M):
	return r*r - 2*M*r + a*a 

def Sigma(r, a, theta):
	return r*r + a*a *np.cos(theta)**2
 
def init_photons_grid(
    width, height, fov_deg, r_c, theta_c, phi_c, a, M, in_orbit=False
):
  """Initialise une grille complète de photons (height x width) simultanément."""
  aspect_ratio = width / height
  tan_half_fov = np.tan(np.deg2rad(fov_deg) * 0.5)

  # Grille de coordonnées normalisées des pixels [-1, 1]
  x = np.linspace(0.5, width - 0.5, width)
  y = np.linspace(0.5, height - 0.5, height)
  X, Y = np.meshgrid(x, y)

  u = (2.0 * X / width - 1.0) * aspect_ratio * tan_half_fov
  v = (1.0 - 2.0 * Y / height) * tan_half_fov

  # Direction locale dans le repère de la caméra (regarde vers -r)
  norm = np.sqrt(u * u + v * v + 1.0)
  N_x = u / norm  # Droite (+phi)
  N_y = v / norm  # Haut (-theta)
  N_z = -1.0 / norm  # Avant (-r)

  # Paramètres géométriques ZAMO / FIDO
  sin_th = np.sin(theta_c)
  sin2 = sin_th * sin_th
  sig = Sigma(r_c, a, theta_c)
  delt = Delta(r_c, a, M)

  r2_a2 = r_c * r_c + a * a
  A = r2_a2 * r2_a2 - a * a * delt * sin2
  omega = (2.0 * M * a * r_c) / A
  alpha = np.sqrt((sig * delt) / A)
  varpi = np.sqrt(A / sig) * sin_th

  # Vitesse orbitale relativiste beta de la caméra
  if in_orbit:
    Omega = np.sqrt(M) / (a * np.sqrt(M) + r_c**1.5)
    beta = np.clip((varpi / alpha) * (Omega - omega), -0.999, 0.999)
  else:
    beta = 0.0

  # Aberration relativiste (Passage caméra -> FIDO)
  gamma_inv = np.sqrt(1.0 - beta * beta)
  denom = 1.0 - beta * N_x

  n_F_phi = (N_x - beta) / denom  # Droite (+phi)
  n_F_r = (gamma_inv * N_z) / denom  # Avant (-r, car N_z < 0)
  n_F_theta = -(gamma_inv * N_y) / denom  # Haut (+Y correspond à -theta !)

  # Impulsions covariantes dans Boyer-Lindquist
  p_r = n_F_r * np.sqrt(sig / delt)
  p_theta = n_F_theta * np.sqrt(sig)
  p_phi = n_F_phi * varpi

  # Normalisation par l'énergie à l'infini (E = 1.0)
  E_inf = alpha * 1.0 + omega * p_phi
  p_r /= E_inf
  p_theta /= E_inf
  p_phi /= E_inf

  # Tableaux d'état 2D (height, width)
  r = np.full((height, width), r_c, dtype=np.float64)
  theta = np.full((height, width), theta_c, dtype=np.float64)
  phi = np.full((height, width), phi_c, dtype=np.float64)

  return r, theta, phi, p_r, p_theta, p_phi
  
# to define a photon we need 6 vars: (r, th, phi) and (p_r, p_th, p_phi)
# its energy E = 1 and Lz momentum = p_phi

def compute_derivatives(r, theta, p_r, p_theta, p_phi, a, M):
	E = 1.0
	Lz = p_phi

	sin_th = np.sin(theta)
	cos_th = np.cos(theta)
	sin2 = np.maximum(sin_th * sin_th, 1e-12)
	cos2 = cos_th * cos_th

	sig = Sigma(r, a, theta)
	delt = Delta(r, a, M)

	P = (r * r + a * a) * E - a * Lz
	Lz_aE = Lz - a * E
	R_val = P * P - delt * (Lz_aE * Lz_aE)
	Theta_val = cos2 * (-a * a * E * E + (Lz * Lz) / sin2)

	dr = (delt / sig) * p_r
	dtheta = p_theta / sig
	dphi = (2.0 * M * a * r * E - (sig - 2.0 * M * r) * (Lz / sin2)) / (
	  sig * delt
	)

	dR_dr = 4.0 * r * E * P - 2.0 * (r - M) * (Lz_aE * Lz_aE)
	dTheta_dth = 2.0 * cos_th * sin_th * (a * a * E * E - (Lz * Lz) / (sin2 * sin2))

	term_common = delt * p_r * p_r + p_theta * p_theta - R_val / delt - Theta_val
	d_R_over_Delta = (dR_dr * delt - 2.0 * (r - M) * R_val) / (delt * delt)

	dp_r = -(r - M) * (p_r * p_r) / sig + d_R_over_Delta / (2.0 * sig)
	dp_theta = dTheta_dth / (2.0 * sig)

	return dr, dtheta, dphi, dp_r, dp_theta
	
def init_photon_interstellar(
    r_c, theta_c, phi_c, N_x, N_y, N_z, a, M, in_orbit=True
):
	sin_th = np.sin(theta_c)
	cos_th = np.cos(theta_c)
	sin2 = sin_th * sin_th

	sig = Sigma(r_c, a, theta_c)
	delt = Delta(r_c, a, M)

	# Geometrical parameters FIDO
	A = (r_c * r_c + a * a) ** 2 - a * a * delt * sin2
	omega = (2.0 * M * a * r_c) / A  
	alpha = np.sqrt((sig * delt) / A)
	varpi = np.sqrt(A / sig) * sin_th 

	#relativistic orbital speed
	if in_orbit:
	# Relativistic Keplerian angular speed
		Omega = np.sqrt(M) / (a * np.sqrt(M) + r_c**1.5)
		beta = (varpi / alpha) * (Omega - omega)
		# numerical security
		beta = np.clip(beta, -0.999, 0.999)
	else:
		beta = 0.0

	# relativistic aberration : Cam (N) to FIDO (n_F) (Équation A.9)
	# align cm dir on phi
	gamma_inv = np.sqrt(1.0 - beta * beta)
	denom = 1.0 - beta * N_x  # N_x est aligné avec la direction du mouvement (phi)

	# n_F is the direction of propagation of the photon in inverse time
	n_F_phi = (-N_x + beta) / denom
	n_F_r = -(gamma_inv * N_z) / denom  # Cam's Z axis points towards r
	n_F_theta = (gamma_inv * N_y) / denom  # Axis Y (top) opposed to theta (sud)

	# useful later
	redshift_factor = alpha * np.sqrt(1.0 - beta * beta) / denom

	# Conversion from Fido to relativity
	# we put E_fido = 1.0 locally
	p_r = n_F_r * np.sqrt(sig / delt)
	p_theta = n_F_theta * np.sqrt(sig)
	p_phi = n_F_phi * varpi

	# global enery conserved 
	E_inf = alpha * 1.0 + omega * p_phi

	# Normalisation for E = 1
	p_r /= E_inf
	p_theta /= E_inf
	p_phi /= E_inf

	# initial state of the photon and redshift for color rendering
	state = np.array([r_c, theta_c, phi_c, p_r, p_theta, p_phi])
	return state, redshift_factor
	
	
def step_rk4(r, theta, phi, p_r, p_theta, p_phi, h, a, M):
  k1_r, k1_th, k1_ph, k1_pr, k1_pth = compute_derivatives(
      r, theta, p_r, p_theta, p_phi, a, M
  )
  k2_r, k2_th, k2_ph, k2_pr, k2_pth = compute_derivatives(
      r + 0.5 * h * k1_r,
      theta + 0.5 * h * k1_th,
      p_r + 0.5 * h * k1_pr,
      p_theta + 0.5 * h * k1_pth,
      p_phi,
      a,
      M,
  )
  k3_r, k3_th, k3_ph, k3_pr, k3_pth = compute_derivatives(
      r + 0.5 * h * k2_r,
      theta + 0.5 * h * k2_th,
      p_r + 0.5 * h * k2_pr,
      p_theta + 0.5 * h * k2_pth,
      p_phi,
      a,
      M,
  )
  k4_r, k4_th, k4_ph, k4_pr, k4_pth = compute_derivatives(
      r + h * k3_r,
      theta + h * k3_th,
      p_r + h * k3_pr,
      p_theta + h * k3_pth,
      p_phi,
      a,
      M,
  )

  r += (h / 6.0) * (k1_r + 2.0 * k2_r + 2.0 * k3_r + k4_r)
  theta += (h / 6.0) * (k1_th + 2.0 * k2_th + 2.0 * k3_th + k4_th)
  phi += (h / 6.0) * (k1_ph + 2.0 * k2_ph + 2.0 * k3_ph + k4_ph)
  p_r += (h / 6.0) * (k1_pr + 2.0 * k2_pr + 2.0 * k3_pr + k4_pr)
  p_theta += (h / 6.0) * (k1_pth + 2.0 * k2_pth + 2.0 * k3_pth + k4_pth)

  return r, theta, phi, p_r, p_theta


# ============================================================================
# 3. VOÛTE CÉLESTE & PROGRAMME PRINCIPAL (def main)
# ============================================================================


def sample_sky(theta, phi):
  """Voûte céleste avec repliement sphérique correct aux pôles."""
  # Ramène theta dans [0, 2*pi]
  th = np.mod(theta, 2.0 * np.pi)
  ph = phi.copy()

  # Si th > pi, on a franchi un pôle : on replie th dans [0, pi] et on tourne phi de pi
  over_pole = th > np.pi
  th[over_pole] = 2.0 * np.pi - th[over_pole]
  ph[over_pole] += np.pi

  u = np.mod(ph, 2.0 * np.pi)
  v = th

  # Lignes de grille douces
  grid_u = np.abs(np.cos(u * 6.0)) ** 32
  grid_v = np.abs(np.cos(v * 6.0)) ** 32
  grid = np.maximum(grid_u, grid_v)

  galactic_band = np.exp(-(((v - np.pi / 2.0) * 4.0) ** 2))

  r = np.clip(15 + galactic_band * 90 + grid * 160, 0, 255) / 255.0
  g = np.clip(20 + galactic_band * 110 + grid * 180, 0, 255) / 255.0
  b = np.clip(45 + galactic_band * 180 + grid * 220, 0, 255) / 255.0

  return np.stack([r, g, b], axis=-1)


def main():
  # Paramètres de rendu
  WIDTH, HEIGHT = 600, 300
  FOV = 45.0
  MAX_STEPS = 2000
  R_MAX = 35.0

  # Paramètres du trou noir de Kerr
  M = 1.0
  a = 0.95
  r_plus = M + np.sqrt(M * M - a * a)

  # Paramètres de l'étoile en orbite
  star_r = 7.0
  star_theta = np.pi
  star_phi = 2.8  # Placée derrière le trou noir pour observer l'effet de lentille
  star_radius = 1.3

  rho_s = np.sqrt(star_r**2 + a**2)
  star_x = rho_s * np.sin(star_theta) * np.cos(star_phi)
  star_y = rho_s * np.sin(star_theta) * np.sin(star_phi)
  star_z = star_r * np.cos(star_theta)

  # Position de la caméra
  cam_r = 22.0
  cam_theta = np.pi / 2.0 - 1.0
  cam_phi = 0.0
  camera_in_orbit = False  # Mets True pour activer l'aberration relativiste

  print(f"Initialisation de {WIDTH * HEIGHT} photons...")
  r, theta, phi, p_r, p_theta, p_phi = init_photons_grid(
      WIDTH, HEIGHT, FOV, cam_r, cam_theta, cam_phi, a, M, camera_in_orbit
  )

  # Image finale et masques d'état des rayons
  image = np.zeros((HEIGHT, WIDTH, 3), dtype=np.float64)
  active = np.ones((HEIGHT, WIDTH), dtype=bool)

  print("Intégration des géodésiques (RK4)...")
  for step in range(MAX_STEPS):
    if not np.any(active):
      break

    # 1. Capture par l'horizon des événements
    hit_horizon = active & (r <= r_plus * 1.02)
    active[hit_horizon] = False

    # 2. Collision avec l'étoile en orbite
    rho = np.sqrt(r * r + a * a)
    sin_th = np.sin(theta)
    px = rho * sin_th * np.cos(phi)
    py = rho * sin_th * np.sin(phi)
    pz = r * np.cos(theta)

    dist_sq = (px - star_x) ** 2 + (py - star_y) ** 2 + (pz - star_z) ** 2
    hit_star = active & (dist_sq <= star_radius**2)

    if np.any(hit_star):
      limb = 1.0 - (dist_sq[hit_star] / (star_radius**2))
      image[hit_star, 0] = 1.0
      image[hit_star, 1] = (180 + 75 * limb) / 255.0
      image[hit_star, 2] = (80 + 175 * limb) / 255.0
      active[hit_star] = False

    # 3. Échappement vers la voûte céleste
    hit_sky = active & (r >= R_MAX)
    if np.any(hit_sky):
      sky_colors = sample_sky(theta[hit_sky], phi[hit_sky])
      image[hit_sky] = sky_colors
      active[hit_sky] = False

    # 4. Avancement RK4 uniquement sur les rayons encore actifs
    if np.any(active):
      h = np.clip(0.04 * (r[active] - r_plus), 0.005, 0.12)
      (
          r[active],
          theta[active],
          phi[active],
          p_r[active],
          p_theta[active],
      ) = step_rk4(
          r[active],
          theta[active],
          phi[active],
          p_r[active],
          p_theta[active],
          p_phi[active],
          h,
          a,
          M,
      )

  print("Rendu terminé !")
  plt.figure(figsize=(10, 5.6))
  plt.imshow(image)
  plt.axis("off")
  plt.title(f"Trou noir de Kerr (a={a}) & Étoile en orbite")
  plt.tight_layout()
  plt.savefig("kerr_python_render.png", dpi=150, bbox_inches="tight")
  plt.show()


if __name__ == "__main__":
  main()	
	
	
	
	
