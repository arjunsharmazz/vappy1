from dataclasses import dataclass, field

from ...settings import current_avatar_name, get_settings


def _persona(key):
    return lambda: get_settings()['persona'][key]


@dataclass(frozen=True)
class Personality:
    # The name the person chose for this avatar ("" = not named yet; it never names itself).
    avatar_name: str = field(default_factory=current_avatar_name.get)
    speaking_style: str = field(default_factory=_persona('speaking_style'))
    response_length: str = 'short'


def name_line(name):
    if name:
        return f'The person gave you the name "{name}"; that is your name. '
    return ('You have no name yet: the person will choose one for you. If asked your name, say they can give you '
            'any name they like. Never call yourself "Living Avatar", "AI frame" or any other name. ')
