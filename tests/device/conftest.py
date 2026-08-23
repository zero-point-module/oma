def pytest_addoption(parser):
    parser.addoption(
        "--port",
        action="store",
        default=None,
        help="Serial port for a live Oma boot test, for example COM6.",
    )
