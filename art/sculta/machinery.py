"""Tracked handling equipment for the quay and a short-mast parts ferry for the hangar."""

from math import cos, radians, sin


def undercarriage(m):
    # Both machines share a low ballasted drive. Y=0 sits on the floor.
    p = m.plate
    p("black", (0, 0.244, 0), (0.947, 0.295, 0.874), 0.055)
    p("iron", (0, 0.356, 0.066), (0.844, 0.245, 0.959), 0.036)
    for s in (-1, 1):
        x = s * 0.459
        p("rubber", (x, 0.233, 0), (0.316, 0.421, 1.172), 0.103)
        for z in (-0.39, -0.13, 0.13, 0.39):
            m.add("cyl(0.157,0.323,segs=12,axis=x)", "iron", (x, 0.204, z))
            m.add("cyl(0.098,0.03,segs=10,axis=x)", "brass", (x + s * 0.167, 0.204, z))
            m.add("cyl(0.06,0.033,segs=8,axis=x)", "rubber", (x + s * 0.187, 0.204, z))
        for end in (-1, 1):
            # Ground shoes continue around each idler and under the track.
            for k in range(7):
                angle = radians(30 * k)
                z = end * (0.374 + 0.211 * sin(angle))
                p(
                    "black",
                    (x, 0.239 + 0.211 * cos(angle), z),
                    (0.329, 0.048, 0.086),
                    tilt=end * 30 * k,
                )
            for k in range(3):
                p("black", (x, 0.027, end * (0.065 + k * 0.109)), (0.329, 0.052, 0.081))
        p("olive", (x, 0.487, -0.053), (0.359, 0.069, 1.123), 0.011)
        p("ochre", (x, 0.452, 0.494), (0.35, 0.107, 0.104), tilt=28)
        p("rubber", (s * 0.316, 0.267, 0.559), (0.066, 0.205, 0.071))
    for k in range(7):
        p("steel", ((k - 3) * 0.064, 0.294, 0.557), (0.029, 0.166, 0.032), roll=-14)
    m.add("cyl(0.411,0.133,segs=16)", "rubber", (0, 0.496, -0.067))
    m.add("cyl(0.386,0.067,segs=16)", "rust", (0, 0.549, -0.067))
    m.scar((0, 0.423, 0.552), 0.521, 0.053, 9)


def pivot(m, x, y, z, radius, span):
    for mat, r, w in [
        ("black", radius, span),
        ("brass", radius * 0.68, span + 0.023),
        ("steel", radius * 0.38, span + 0.041),
    ]:
        m.add(f"cyl({r},{w},axis=x,segs=10)", mat, (x, y, z))


def mast(m):
    # Counterweight and exposed, telescoping twin rails. Origin on the yaw bearing.
    p = m.plate
    p("iron", (0, 0.164, -0.151), (0.828, 0.316, 0.679), 0.054)
    p("olive", (0, 0.422, -0.286), (0.594, 0.487, 0.429), 0.036)
    for s in (-1, 1):
        x = s * 0.309
        p("black", (x, 0.503, -0.163), (0.116, 1.039, 0.186), 0.014)
        p("steel", (x, 0.548, -0.056), (0.058, 0.921, 0.053))
        p("brass", (x, 0.854, 0.017), (0.09, 0.113, 0.124), 0.01)
        m.add("cyl(0.043,0.513,segs=8)", "rust", (s * 0.221, 0.292, 0.119))
        m.add("cyl(0.021,0.318,segs=8)", "nickel", (s * 0.221, 0.69, 0.119))
        p("iron", (s * 0.185, 0.319, 0.132), (0.124, 0.522, 0.193), 0.012, roll=-s * 17)
    for k in range(6):
        p("black", (0, 0.294 + 0.063 * k, -0.516), (0.521, 0.035, 0.074), tilt=-19)
        p("iron", (0, 0.224 + 0.068 * k, 0.029), (0.301, 0.035, 0.076))
    p("steel", (0, 0.986, -0.147), (0.723, 0.107, 0.176), 0.012)
    m.cable(
        [
            (-0.31, 0.886, -0.238),
            (-0.428, 0.654, -0.392),
            (-0.415, 0.302, -0.447),
            (-0.256, 0.167, -0.423),
        ],
        0.033,
    )
    m.cable(
        [
            (0.271, 0.844, -0.061),
            (0.484, 0.591, -0.291),
            (0.454, 0.316, -0.376),
            (0.318, 0.123, -0.401),
        ],
        0.027,
        "patina",
    )


def grapple(m):
    # A bent lower jaw and two opposing teeth grip the edges of a freight case.
    p = m.plate
    x = 0.514
    p("ochre", (x, 0.65, 0.119), (0.189, 0.179, 0.642), 0.023, tilt=-36)
    p("rust", (x, 0.354, 0.426), (0.145, 0.142, 0.43), 0.015, tilt=-52)
    p("nickel", (x - 0.108, 0.501, 0.212), (0.042, 0.054, 0.403), tilt=-47)
    for y, z in [(0.848, -0.132), (0.478, 0.373), (0.196, 0.546)]:
        pivot(m, x, y, z, 0.111, 0.226)
    for s in (-1, 1):
        u = x + s * 0.083
        p("steel", (u, 0.144, 0.674), (0.068, 0.062, 0.306), tilt=-19)
        p("olive", (u, 0.281, 0.662), (0.061, 0.076, 0.244), tilt=33)
        p("nickel", (u, 0.291, 0.804), (0.057, 0.065, 0.142), tilt=-39)
        p("rust", (u, 0.119, 0.817), (0.066, 0.081, 0.079), tilt=30)
    m.cable(
        [(x, 0.784, -0.18), (x, 0.89, 0.113), (x, 0.715, 0.371), (x, 0.453, 0.48)],
        0.028,
    )


def nailer(m):
    p = m.plate
    # Tool magazine and hexagonal driver, fed from the power unit.
    x = -0.507
    p("olive", (x, 0.58, 0.027), (0.206, 0.198, 0.618), 0.018, tilt=-51)
    pivot(m, x, 0.792, -0.178, 0.146, 0.247)
    p("iron", (x, 0.351, 0.302), (0.262, 0.269, 0.639), 0.029)
    p("ochre", (x, 0.49, 0.241), (0.287, 0.094, 0.452), 0.013)
    p("steel", (x, 0.152, 0.277), (0.175, 0.282, 0.184), tilt=-15)
    for mat, z, r in [
        ("black", 0.545, 0.158),
        ("steel", 0.624, 0.136),
        ("rust", 0.702, 0.117),
        ("iron", 0.739, 0.083),
        ("rubber", 0.768, 0.048),
    ]:
        m.add(f"cyl({r},0.111,axis=y,segs=8)", mat, (x, 0.36, z))
    for i in range(5):
        p("brass", (-0.649, 0.371, 0.12 + i * 0.06), (0.063, 0.15, 0.032), tilt=-13)
    m.cable(
        [
            (-0.408, 0.184, -0.256),
            (-0.646, 0.093, -0.178),
            (-0.657, 0.065, 0.044),
            (-0.57, 0.226, 0.15),
        ],
        0.035,
    )


def porter(m):
    service_head(m, armed=True)


def service_head(m, armed=False):
    mast(m)
    if armed:
        grapple(m)
        nailer(m)
    p = m.plate
    # Recessed optical bar behind a dented off-centre weather visor.
    p("iron", (0, 0.849, 0.113), (0.514, 0.292, 0.363), 0.018)
    p("rubber", (0, 0.849, 0.304), (0.471, 0.189, 0.064))
    p("olive", (0, 0.989, 0.165), (0.61, 0.101, 0.464), 0.013, tilt=-7)
    p("rust", (0, 0.947, 0.399), (0.576, 0.041, 0.034))
    p("brass", (-0.173, 1.028, 0.139), (0.066, 0.042, 0.443), tilt=-7)
    m.scar((0, 0.956, 0.42), 0.54, 0.043, 12)
    p("iron", (0, 0.451, 0.176), (0.432, 0.424, 0.177), 0.025, tilt=-11)
    p("ochre", (0, 0.351, 0.289), (0.487, 0.187, 0.057), 0.008)
    for i in range(5):
        p("rubber", ((i - 2) * 0.088, 0.35, 0.322), (0.031, 0.143, 0.017), roll=-28)
    m.rust((0, 0.435, 0.336), 0.43, 0.134, 8)
    for s in (-1, 1):
        p("iron", (s * 0.414, 0.812, -0.094), (0.173, 0.359, 0.281), 0.012)
        p("ochre", (s * 0.445, 0.874, 0.066), (0.172, 0.219, 0.067), 0.008)
        m.scar((s * 0.446, 0.883, 0.101), 0.16, 0.191, 7)
    # Repeated service work left one cheek in primer and a dark drip line
    # beneath the visor. The rack is still exposed behind the new guard.
    p("brass", (0.202, 0.624, 0.236), (0.073, 0.188, 0.134), tilt=-11)
    p("iron", (-0.044, 0.56, 0.252), (0.351, 0.178, 0.11), tilt=-11)
    for k in range(4):
        p("steel", (-0.041, 0.508 + k * 0.037, 0.314), (0.29, 0.022, 0.057), tilt=-21)
    for s in (-1, 1):
        m.cable(
            [
                (s * 0.25, 0.806, 0.141),
                (s * 0.289, 0.626, 0.247),
                (s * 0.3, 0.316, 0.326),
                (s * 0.19, 0.127, 0.29),
            ],
            0.022,
        )
        p("steel", (s * 0.219, 0.781, 0.362), (0.028, 0.122, 0.026))
        m.rust((s * 0.457, 0.98, 0.103), 0.127, 0.184, 5)
    m.scar((0, 0.396, 0.33), 0.419, 0.094, 9)
    m.rust((0, 0.721, 0.268), 0.405, 0.106, 9)
    m.scar((0, 0.213, 0.269), 0.507, 0.125, 8)
    p("black", (-0.319, 1.13, -0.137), (0.119, 0.36, 0.113))
    p("brass", (-0.319, 1.286, -0.137), (0.153, 0.065, 0.153))
    p("rubber", (0.334, 1.102, -0.1), (0.036, 0.293, 0.036), roll=-8)


def surveyor(m):
    # An offset operatorless forklift with a pair of steel hydraulic rams.
    mast(m)
    p = m.plate
    p("ochre", (0, 1.075, -0.103), (0.821, 0.143, 0.238), 0.017)
    p("rubber", (-0.144, 1.115, -0.236), (0.421, 0.074, 0.078))
    p("iron", (-0.146, 1.115, 0.082), (0.462, 0.195, 0.254), 0.012)
    p("black", (-0.146, 1.115, 0.212), (0.376, 0.141, 0.069))
    p("cyan", (-0.146, 1.114, 0.251), (0.292, 0.052, 0.019))
    p("steel", (0.292, 1.133, -0.12), (0.079, 0.222, 0.078))
    p("amber", (0.292, 1.275, -0.12), (0.129, 0.105, 0.135))
    m.rust((0.052, 1.122, 0.023), 0.554, 0.092, 8)


def lens(m, material):
    m.plate(material, (0, 0.851, 0.344), (0.392, 0.069, 0.021))
    m.plate(material, (-0.315, 1.15, -0.061), (0.073, 0.114, 0.036))
