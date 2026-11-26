// A made-up guest-network captive portal page in the style of the pfSense portals the clock logs in to,
// used as a test fixture: page noise, inline script, a terms-of-use modal and the login form.
#ifndef PORTAL_PAGE_FIXTURE_H
#define PORTAL_PAGE_FIXTURE_H

static const char PORTAL_PAGE_HTML[] = R"PORTALFIX(<!DOCTYPE html>
<html lang="en">
	<head>
		<meta charset="utf-8">
		<meta name="viewport" content="width=device-width, initial-scale=1.0">
		<meta name="author" content="">
		<title>Guest Wi-Fi</title>
		<link href="captiveportal-bootstrap.min.css" rel="stylesheet">
		<style>
			.formulaire { margin-bottom: 10px; }
			.curpointer { cursor: pointer; }
		</style>
		<script type="text/javascript">
			// a script with markup-looking text, which the parser must not take for a form
			var help = "<form action='nowhere'><input name='fake'></form>";
			function check() { return document.getElementById("termsOfUse").checked && 1 < 2; }
		</script>
	</head>
	<body>
		<div id="conditions" class="modal fade">
			<div class="modal-dialog">
				<div class="modal-content">
					<div class="modal-header">
						<button type="button" class="close" data-dismiss="modal" aria-hidden="true">&times;</button>
						<h4 class="modal-title">Terms of use</h4>
					</div>
					<div class="modal-body">
						This wireless network is offered as a courtesy to guests. Use it in a legal and responsible manner.<br/>
						The connection is not encrypted; do not send sensitive information without a secure protocol.<br/>
					</div>
					<div class="modal-footer">
				<button type="button" class="btn btn-primary" data-dismiss="modal">I've read</button>
					</div>
				</div>
			</div>
		</div>
		<div class="container">
			<div class="row">
				<div class="col-md-4 col-md-offset-4">
					<div class="panel">
						<form id="enregistrement" method='post' action="?zone=lan&redirurl=http://neverssl.com/&language=en">
							<fieldset>
								<div class="form-group">
										<input type="email" class="form-control formulaire" id="emailAddress" name="emailAddress" value="" placeholder="E-mail Address">
								</div>
								<div class="form-group">
										<div class="input-group">
											<input type="password" class="form-control formulaire" id="code" name="code" value="" placeholder="Guest Wi-Fi Password">
										</div>
								</div>
								<div class="checkbox">
									<label>
										<input type="checkbox" name="termsOfUse" id="termsOfUse" value="termsOfUSe">
										<span></span>I accept the <a class="curpointer" data-toggle="modal" data-target="#conditions">Terms of use</a>
									</label>
								</div>
								<div class="form-group">
										<input type="submit" class="btn btn-signin right" name="connecter" value="Connect">
								</div>
							</fieldset>
							<input type="hidden" name="connect" value="true">
						</form>
					</div>
				</div>
			</div>
		</div>
		<script type="text/javascript">
			var messages = { emailAddress: "Please enter your e-mail address", code: "Please enter the password" };
		</script>
	</body>
</html>
)PORTALFIX";

#endif
