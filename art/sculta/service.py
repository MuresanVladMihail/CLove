"""Station 07 freight skid, sliding carriage and field-service cabinet, in metres."""

from math import cos, radians, sin


def carriage(m):
    # The long heels keep the lift clear of the tracks at ground level.
    p = m.plate
    p("iron", (0, 0.62, 0.297), (0.798, 0.3, 0.106), 0.017)
    for s in (-1, 1):
        x = s * 0.261
        p("steel", (x, 0.574, 0.496), (0.106, 0.115, 0.48))
        p("brass", (x, 0.319, 0.676), (0.109, 0.682, 0.089), 0.012)
        p("steel", (x, 0, 1.043), (0.133, 0.061, 0.82), 0.008)
        p("nickel", (x, -0.007, 1.463), (0.136, 0.029, 0.123), tilt=9)


def pallet(m):
    # Local zero is the foot of the skid. Open channels accept both tines.
    p = m.plate
    for x in (-0.458, 0, 0.458):
        p("rust", (x, 0.076, 0), (0.116, 0.15, 0.682), 0.012)
    p("brass", (0, 0.176, 0), (1.048, 0.052, 0.704), 0.009)
    p("olive", (0, 0.412, 0), (0.973, 0.432, 0.651), 0.038)
    for x in (-0.338, 0.338):
        p("rubber", (x, 0.421, 0), (0.078, 0.464, 0.695))
        for s in (-1, 1):
            p("brass", (x, 0.44, s * 0.349), (0.109, 0.092, 0.035))
    for s in (-1, 1):
        p("iron", (0, 0.439, s * 0.33), (0.468, 0.184, 0.035))
        for i in range(4):
            p("ochre", ((i - 1.5) * 0.088, 0.44, s * 0.354), (0.052, 0.157, 0.018), roll=-24)
        p("steel", (s * 0.491, 0.45, 0), (0.047, 0.157, 0.444))
        p("black", (s * 0.508, 0.45, 0), (0.025, 0.066, 0.348))
    for x in (-0.185, 0.185):
        p("black", (x, 0.655, 0), (0.058, 0.094, 0.401))
    m.scar((0, 0.263, 0.332), 0.454, 0.112, 9)


def cartridge(m):
    p = m.plate
    p("orange", (0, 0, 0), (0.31, 0.254, 0.315), 0.021)
    for x in (-0.133, 0.133):
        p("brass", (x, 0, 0), (0.045, 0.273, 0.329), 0.007)
    for i in range(3):
        p("lamp", ((i - 1) * 0.06, 0, 0), (0.03, 0.275, 0.323))
    for s in (-1, 1):
        p("amber", (s * 0.158, 0, 0), (0.024, 0.08, 0.203))


def cabinet(m):
    p = m.plate
    p("black", (0, 0.855, 0), (1.507, 1.71, 0.159), 0.028)
    p("iron", (0, 0.999, 0.079), (1.455, 1.265, 0.15), 0.028)
    p("oxide", (0, 1.684, 0.124), (1.586, 0.104, 0.422), 0.017, tilt=5)
    for s in (-1, 1):
        x = 0.667 * s
        p("steel", (x, 0.961, 0.15), (0.053, 1.25, 0.053))
        for y in (0.39, 1.29, 1.56):
            p("brass", (x, y, 0.186), (0.063, 0.063, 0.036))
        p("iron", (s * 0.352, 0.196, 0.09), (0.126, 0.391, 0.125))
    for i in range(6):
        p("rubber", (0, 0.645 + i * 0.086, 0.16), (0.331, 0.044, 0.03), tilt=-17)
    # The left cradle lines up with the grapple. The driver locks the right contacts.
    p("rubber", (-0.514, 0.763, 0.169), (0.366, 0.384, 0.058))
    for y in (0.572, 0.951):
        p("ochre", (-0.514, y, 0.231), (0.363, 0.059, 0.211))
    p("rust", (0.507, 0.92, 0.192), (0.306, 0.48, 0.078))
    for y in (0.81, 1.03):
        p("brass", (0.507, y, 0.248), (0.155, 0.124, 0.053))
    p("black", (0, 1.416, 0.172), (1.229, 0.234, 0.068), 0.014)
    for i in range(8):
        p("ochre", ((i - 3.5) * 0.107, 0.377, 0.173), (0.068, 0.116, 0.035), roll=-26)
    m.rust((0.068, 1.268, 0.158), 0.472, 0.16, 5)


def fault(m):
    for x in (-0.492, -0.392, -0.292):
        m.plate("alarm", (x, 1.42, 0.216), (0.067, 0.119, 0.035), roll=-17)


def powered(m):
    for i in range(11):
        m.plate("cyan", ((i - 5) * 0.098, 1.42, 0.216), (0.073, 0.13, 0.036))
    m.plate("lamp", (0, 1.617, 0.311), (1.191, 0.059, 0.092))
    # The power bus behind the louvres is visible from the dock.
    for i in range(6):
        m.plate("cyan", (0, 0.645 + i * 0.086, 0.179), (0.163, 0.02, 0.023))


def dock(m):
    for x in (-0.608, 0.608):
        m.plate("iron", (x, 0.014, 0), (0.134, 0.028, 0.967))
        for i in range(4):
            m.plate("ochre", (x, 0.031, (i - 1.5) * 0.224), (0.127, 0.014, 0.121))


def weld(m):
    # Short streaks fan out from the bit. The draw pass rotates each burst.
    for i in range(14):
        angle = m.rng.uniform(-78, 78)
        reach = m.rng.uniform(0.13, 0.54)
        x, y = sin(radians(angle)) * reach, -cos(radians(angle)) * reach
        m.plate("lamp" if i % 2 else "amber", (x, y, -reach / 2),
                (0.013, reach / 3, 0.014), roll=angle, tilt=22)
    m.plate("frost", (0, 0, 0), (0.073, 0.071, 0.058))
